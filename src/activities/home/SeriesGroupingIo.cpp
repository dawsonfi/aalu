// SD/EPUB half of SeriesGrouping. Kept out of SeriesGrouping.cpp so the
// predicates there stay free of the storage, JSON and EPUB headers and can be
// host-tested (test/series_grouping).
#include <ArduinoJson.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <unordered_map>
#include <utility>

#include "SeriesGrouping.h"
#include "components/UITheme.h"

namespace SeriesGrouping {

namespace {

void emitProgress(GfxRenderer& renderer, const Rect& popupRect, int processed, int total) {
  const int denom = total > 0 ? total : 1;
  int pct = (processed * 100) / denom;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  UITheme::getInstance().getTheme().fillPopupProgress(renderer, popupRect, pct);
}

// Persisted at /.crosspoint/series_counts.json so the shelf badge can show the
// real total for a series, not just the members that survive in the shelf's own
// book list. Counts are only written after a drill-in walks the disk, so the
// badge corrects itself on the next entry.
constexpr char kCountsFile[] = "/.crosspoint/series_counts.json";
constexpr char kBooksDir[] = "/.crosspoint/series_books";
std::unordered_map<std::string, int> seriesCounts;
bool seriesCountsLoaded = false;

// Hash-encoded filesystem-safe filename for the per-series book cache. The hash
// is std::hash<std::string>, the same scheme Epub::Epub uses for its cache dir,
// so a hypothetical collision merely overwrites the loser, who rebuilds.
std::string keyToBooksFile(const std::string& key) {
  const uint64_t h = static_cast<uint64_t>(std::hash<std::string>{}(key));
  char buf[40];
  std::snprintf(buf, sizeof(buf), "%s/%016llx.json", kBooksDir, static_cast<unsigned long long>(h));
  return buf;
}

bool persistSeriesCounts() {
  JsonDocument doc;
  JsonObject obj = doc.to<JsonObject>();
  for (const auto& [key, count] : seriesCounts) {
    if (count <= 0) continue;
    obj[key] = count;
  }
  String json;
  serializeJson(doc, json);
  Storage.mkdir("/.crosspoint");
  return Storage.writeFile(kCountsFile, json);
}

bool containsPath(const std::vector<std::string>& paths, const std::string& path) {
  return std::any_of(paths.begin(), paths.end(), [&](const std::string& p) { return p == path; });
}

}  // namespace

void loadSeriesCounts() {
  seriesCountsLoaded = true;
  seriesCounts.clear();
  if (!Storage.exists(kCountsFile)) return;
  String json = Storage.readFile(kCountsFile);
  if (json.isEmpty()) return;

  JsonDocument doc;
  if (deserializeJson(doc, json.c_str())) {
    LOG_ERR("SDISC", "series_counts.json parse failed");
    return;
  }
  JsonObject obj = doc.as<JsonObject>();
  for (JsonPair kv : obj) {
    const int count = kv.value().as<int>();
    if (count > 0) {
      seriesCounts.emplace(kv.key().c_str(), count);
    }
  }
  LOG_DBG("SDISC", "Loaded %d series counts", static_cast<int>(seriesCounts.size()));
}

int lookupSeriesCount(const std::string& key) {
  if (!seriesCountsLoaded) loadSeriesCounts();
  if (key.empty()) return -1;
  auto it = seriesCounts.find(key);
  return (it == seriesCounts.end()) ? -1 : it->second;
}

void recordSeriesCount(const std::string& key, int count) {
  if (key.empty() || count <= 0) return;
  if (!seriesCountsLoaded) loadSeriesCounts();
  auto it = seriesCounts.find(key);
  if (it != seriesCounts.end() && it->second == count) return;  // no-op write avoidance
  seriesCounts[key] = count;
  if (!persistSeriesCounts()) {
    LOG_ERR("SDISC", "Failed to persist series_counts.json");
  }
}

bool loadCachedBooks(const std::string& key, std::vector<SeriesBook>& outBooks) {
  if (key.empty()) return false;
  const std::string path = keyToBooksFile(key);
  if (!Storage.exists(path.c_str())) return false;

  String json = Storage.readFile(path.c_str());
  if (json.isEmpty()) return false;

  JsonDocument doc;
  if (deserializeJson(doc, json.c_str())) {
    LOG_ERR("SDISC", "series_books cache parse failed for %s", path.c_str());
    return false;
  }

  JsonArray arr = doc["books"].as<JsonArray>();
  outBooks.clear();
  outBooks.reserve(arr.size());
  for (JsonObject obj : arr) {
    SeriesBook book;
    book.path = obj["path"] | std::string("");
    book.title = obj["title"] | std::string("");
    book.seriesName = obj["seriesName"] | std::string("");
    JsonVariantConst index = obj["seriesIndex"];
    if (index.is<float>()) book.seriesIndex = index.as<float>();
    if (book.path.empty()) continue;
    outBooks.push_back(std::move(book));
  }
  return !outBooks.empty();
}

bool saveCachedBooks(const std::string& key, const std::vector<SeriesBook>& books) {
  if (key.empty() || books.empty()) return false;

  JsonDocument doc;
  doc["key"] = key;
  JsonArray arr = doc["books"].to<JsonArray>();
  for (const SeriesBook& book : books) {
    JsonObject obj = arr.add<JsonObject>();
    obj["path"] = book.path;
    obj["title"] = book.title;
    if (!book.seriesName.empty()) obj["seriesName"] = book.seriesName;
    if (book.seriesIndex) obj["seriesIndex"] = *book.seriesIndex;
  }

  Storage.mkdir(kBooksDir);
  String json;
  serializeJson(doc, json);
  const std::string path = keyToBooksFile(key);
  if (!Storage.writeFile(path.c_str(), json)) {
    LOG_ERR("SDISC", "Failed to write series_books cache: %s", path.c_str());
    return false;
  }
  return true;
}

std::vector<SeriesBook> discoverSeriesMembers(std::vector<SeriesBook> seedBooks, GfxRenderer& renderer,
                                              const Rect& popupRect, int thumbnailHeight, int maxBooks) {
  if (seedBooks.empty() || maxBooks <= 0 || thumbnailHeight <= 0) return seedBooks;

  std::vector<SeriesBook> result = std::move(seedBooks);

  // Paths drive dedup, pre-seeded with the stack so a book Home already knew
  // about is never emitted twice.
  std::vector<std::string> existingPaths;
  existingPaths.reserve(result.size() + 16);
  for (const auto& b : result) existingPaths.push_back(b.path);

  // A series may legitimately span more than one folder if the user reorganised
  // mid-read; mirroring that keeps discovery consistent with the tile grouping.
  std::vector<std::string> folders;
  folders.reserve(result.size());
  for (const auto& b : result) {
    const std::string dir = parentDir(b.path);
    if (dir.empty()) continue;
    if (std::find(folders.begin(), folders.end(), dir) == folders.end()) {
      folders.push_back(dir);
    }
  }
  if (folders.empty()) return result;

  // Reference seed: the first seed book, also the lowest-order member after the
  // caller sorts the stack. Any candidate that groups with it is part of the stack.
  const SeriesBook reference = result[0];

  // First pass: enumerate EPUB filenames in each folder, no parsing.
  std::vector<std::pair<std::string, std::string>> candidates;  // (folder, filename)
  candidates.reserve(64);
  for (const std::string& folder : folders) {
    HalFile root = Storage.open(folder.c_str());
    if (!root || !root.isDirectory()) {
      if (root) root.close();
      continue;
    }
    root.rewindDirectory();
    char name[500];
    for (HalFile file = root.openNextFile(); file; file = root.openNextFile()) {
      file.getName(name, sizeof(name));
      const bool isDir = file.isDirectory();
      file.close();
      if (isDir) continue;
      const std::string_view filename{name};
      if (FsHelpers::hasEpubExtension(filename)) {
        candidates.emplace_back(folder, std::string(name));
      }
    }
    root.close();
  }

  const int totalCandidates = static_cast<int>(candidates.size());
  emitProgress(renderer, popupRect, 0, totalCandidates);

  // Second pass: parse metadata, apply the group predicate, dedup, append.
  // Sequential to keep peak heap low -- one Epub object alive at a time.
  int processed = 0;
  for (const auto& [folder, filename] : candidates) {
    ++processed;
    if (static_cast<int>(result.size()) >= maxBooks) {
      emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    const std::string fullPath = folder + "/" + filename;
    if (containsPath(existingPaths, fullPath)) {
      emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    Epub epub(fullPath, "/.crosspoint");
    if (!epub.load(false, true)) {
      emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    Epub::SyncMetadata syncMetadata;
    epub.loadSyncMetadata(syncMetadata);

    SeriesBook candidate;
    candidate.path = fullPath;
    candidate.title = epub.getTitle();
    candidate.seriesName = std::move(syncMetadata.series);
    candidate.seriesIndex = syncMetadata.seriesIndex;
    if (!shouldGroup(reference.path, reference.seriesName, candidate.path, candidate.seriesName)) {
      emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    // Generate the thumbnail so a single gen here covers every later open; the
    // shelf reads the same getCoverThumbPath(...) location.
    const std::string thumbPath = UITheme::getCoverThumbPath(epub.getThumbBmpPath(), thumbnailHeight);
    if (!Storage.exists(thumbPath.c_str())) {
      epub.generateThumbBmp(thumbnailHeight);
    }

    existingPaths.push_back(candidate.path);
    result.push_back(std::move(candidate));

    emitProgress(renderer, popupRect, processed, totalCandidates);
  }

  LOG_DBG("SDISC", "Series discovery: total=%d candidates=%d cap=%d", static_cast<int>(result.size()), totalCandidates,
          maxBooks);

  // Persist the count so the shelf badge can show the real total before the user
  // re-opens the viewer.
  recordSeriesCount(countCacheKey(reference.path, reference.seriesName), static_cast<int>(result.size()));

  return result;
}

}  // namespace SeriesGrouping
