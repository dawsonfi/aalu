#include "BookshelfCache.h"

#include <Arduino.h>  // millis
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "components/UITheme.h"

namespace BookshelfCache {

namespace {

constexpr const char* kCacheFile = "/.crosspoint/bookshelf.bin";
constexpr uint8_t kVersion = 2;
constexpr int kProgressUpdateInterval = 2;  // redraw popup every N books

// FNV-1a. Every walk of the card folds the same byte sequence, so two passes
// over an unchanged card land on the same value with no allocation.
constexpr uint32_t kFnvOffsetBasis = 2166136261u;
constexpr uint32_t kFnvPrime = 16777619u;

// Pre-sort working record. `author` is consumed by the sort comparator and
// dropped before persisting -- the cache file holds the slim shape.
struct ScanRecord {
  std::string path;
  std::string title;
  std::string author;
  std::string seriesName;
  std::optional<float> seriesIndex;
};

void emitProgress(GfxRenderer& renderer, const Rect& popupRect, int processed, int total) {
  const int denom = total > 0 ? total : 1;
  int pct = (processed * 100) / denom;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  UITheme::getInstance().getTheme().fillPopupProgress(renderer, popupRect, pct);
}

bool writeU8(HalFile& file, uint8_t value) { return file.write(&value, 1) == 1; }

bool writeU16(HalFile& file, uint16_t value) {
  const uint8_t buf[2] = {static_cast<uint8_t>(value & 0xff), static_cast<uint8_t>(value >> 8)};
  return file.write(buf, 2) == 2;
}

bool writeString(HalFile& file, const std::string& s) {
  const size_t len = s.size();
  if (len > 0xffff) {
    LOG_ERR("BSC", "String too long to persist (%zu bytes)", len);
    return false;
  }
  if (!writeU16(file, static_cast<uint16_t>(len))) return false;
  if (len == 0) return true;
  return file.write(s.data(), len) == static_cast<int>(len);
}

bool writeF32(HalFile& file, float value) {
  uint8_t buf[4];
  std::memcpy(buf, &value, sizeof(buf));
  return file.write(buf, sizeof(buf)) == sizeof(buf);
}

bool writeSeriesIndex(HalFile& file, const std::optional<float>& index) {
  if (!writeU8(file, index.has_value() ? 1 : 0)) return false;
  return !index.has_value() || writeF32(file, *index);
}

bool readU8(HalFile& file, uint8_t& out) { return file.read(&out, 1) == 1; }

bool readU16(HalFile& file, uint16_t& out) {
  uint8_t buf[2];
  if (file.read(buf, 2) != 2) return false;
  out = static_cast<uint16_t>(buf[0]) | (static_cast<uint16_t>(buf[1]) << 8);
  return true;
}

bool readString(HalFile& file, std::string& out) {
  uint16_t len = 0;
  if (!readU16(file, len)) return false;
  out.clear();
  if (len == 0) return true;
  out.resize(len);
  return file.read(out.data(), len) == static_cast<int>(len);
}

bool readF32(HalFile& file, float& out) {
  uint8_t buf[4];
  if (file.read(buf, sizeof(buf)) != static_cast<int>(sizeof(buf))) return false;
  std::memcpy(&out, buf, sizeof(out));
  return true;
}

bool readSeriesIndex(HalFile& file, std::optional<float>& out) {
  uint8_t present = 0;
  if (!readU8(file, present)) return false;
  if (present == 0) {
    out.reset();
    return true;
  }
  float value = 0.0f;
  if (!readF32(file, value)) return false;
  out = value;
  return true;
}

// Sort by author (empty last) -> series name (empty last) -> series index
// (numeric) -> title. Series cluster together under their author, ordered by
// reading sequence; standalones follow within the same author.
bool compareRecords(const ScanRecord& a, const ScanRecord& b) {
  const std::string& aa = a.author.empty() ? std::string("~~~") : a.author;
  const std::string& ba = b.author.empty() ? std::string("~~~") : b.author;
  if (aa != ba) return aa < ba;

  const std::string& as = a.seriesName.empty() ? std::string("~~~") : a.seriesName;
  const std::string& bs = b.seriesName.empty() ? std::string("~~~") : b.seriesName;
  if (as != bs) return as < bs;

  const float ai = a.seriesIndex.value_or(0.0f);
  const float bi = b.seriesIndex.value_or(0.0f);
  if (ai != bi) return ai < bi;

  return a.title < b.title;
}

uint32_t foldSignature(uint32_t signature, const std::string& path) {
  for (const char c : path) {
    signature ^= static_cast<uint8_t>(c);
    signature *= kFnvPrime;
  }
  // Terminate each path so "a/b" + "c" cannot hash like "a" + "/bc".
  signature ^= 0xff;
  signature *= kFnvPrime;
  return signature;
}

// Iterative directory walk (worklist of folder paths) rather than recursive
// calls, so deeply nested SD layouts cannot blow the main task stack.
//
// Returns the signature of the book set it saw and, when `outPaths` is non-null,
// appends every .epub/.xtc full path to it, stopping at `pathLimit` entries
// (0 = uncapped). The limit bounds only that list -- the walk itself reads every
// directory either way, because a signature that depended on the cap would
// differ between the shelf's own scan and a later probe and make the shelf
// re-scan on every entry.
uint32_t walkCard(std::vector<std::string>* outPaths, const int pathLimit) {
  uint32_t signature = kFnvOffsetBasis;
  std::vector<std::string> worklist;
  worklist.reserve(8);
  worklist.emplace_back("/");

  while (!worklist.empty()) {
    const std::string folder = std::move(worklist.back());
    worklist.pop_back();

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

      // Skip dot-prefixed entries (covers `.crosspoint`, `.sleep`, `.git`, etc.)
      // plus the well-known Windows volume metadata directory.
      if (name[0] == '.' || std::strcmp(name, "System Volume Information") == 0) continue;

      std::string childPath = folder;
      if (childPath.empty() || childPath.back() != '/') childPath.push_back('/');
      childPath.append(name);

      if (isDir) {
        worklist.push_back(std::move(childPath));
        continue;
      }

      const std::string_view filename{name};
      if (!FsHelpers::hasEpubExtension(filename) && !FsHelpers::hasXtcExtension(filename)) continue;

      signature = foldSignature(signature, childPath);
      if (outPaths && (pathLimit <= 0 || static_cast<int>(outPaths->size()) < pathLimit)) {
        outPaths->push_back(std::move(childPath));
      }
    }
    root.close();
  }
  return signature;
}

}  // namespace

uint32_t cardSignature() {
  const uint32_t startMs = millis();
  const uint32_t signature = walkCard(nullptr, 0);
  LOG_DBG("BSC", "Card signature %08x in %ums", static_cast<unsigned>(signature),
          static_cast<unsigned>(millis() - startMs));
  return signature;
}

bool exists() { return Storage.exists(kCacheFile); }

bool load(std::vector<Entry>& out, uint32_t& signature) {
  out.clear();
  signature = 0;

  HalFile file;
  if (!Storage.openFileForRead("BSC", kCacheFile, file)) return false;

  uint8_t version = 0;
  if (!readU8(file, version) || version != kVersion) {
    LOG_ERR("BSC", "Unknown bookshelf cache version %u (expected %u)", version, kVersion);
    file.close();
    return false;
  }

  uint16_t count = 0;
  if (!readU16(file, count) || file.read(&signature, sizeof(signature)) != static_cast<int>(sizeof(signature))) {
    file.close();
    return false;
  }

  out.reserve(count);
  for (uint16_t i = 0; i < count; ++i) {
    Entry entry;
    if (!readString(file, entry.path) || !readString(file, entry.title) || !readString(file, entry.seriesName) ||
        !readSeriesIndex(file, entry.seriesIndex)) {
      LOG_ERR("BSC", "Truncated cache file at entry %u/%u", i, count);
      file.close();
      out.clear();
      return false;
    }
    if (entry.path.empty()) continue;
    out.push_back(std::move(entry));
  }
  file.close();
  LOG_DBG("BSC", "Loaded %d entries from cache", static_cast<int>(out.size()));
  return true;
}

bool save(const std::vector<Entry>& entries, const uint32_t signature) {
  Storage.mkdir("/.crosspoint");

  HalFile file;
  if (!Storage.openFileForWrite("BSC", kCacheFile, file)) {
    LOG_ERR("BSC", "Failed to open cache file for write");
    return false;
  }

  const size_t count = std::min<size_t>(entries.size(), 0xffff);
  if (!writeU8(file, kVersion) || !writeU16(file, static_cast<uint16_t>(count)) ||
      file.write(&signature, sizeof(signature)) != static_cast<int>(sizeof(signature))) {
    LOG_ERR("BSC", "Failed to write cache header");
    file.close();
    return false;
  }

  for (size_t i = 0; i < count; ++i) {
    const Entry& e = entries[i];
    if (!writeString(file, e.path) || !writeString(file, e.title) || !writeString(file, e.seriesName) ||
        !writeSeriesIndex(file, e.seriesIndex)) {
      LOG_ERR("BSC", "Failed to write entry %zu", i);
      file.close();
      return false;
    }
  }

  file.close();
  LOG_DBG("BSC", "Saved %zu entries to cache", count);
  return true;
}

void invalidate() {
  if (!Storage.exists(kCacheFile)) return;
  if (Storage.remove(kCacheFile)) {
    LOG_DBG("BSC", "Invalidated bookshelf cache");
  } else {
    LOG_ERR("BSC", "Failed to remove cache file");
  }
}

bool removeBook(const std::string& path) {
  std::vector<Entry> entries;
  uint32_t signature = 0;
  if (!load(entries, signature)) return false;

  auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.path == path; });
  if (it == entries.end()) return false;

  entries.erase(it);
  // The card changed under us (the book is gone), so the stored signature is
  // already stale and the next shelf entry re-scans. That is one scan for a real
  // change, not a standing mismatch: the scan records the new signature.
  return save(entries, signature);
}

bool scan(GfxRenderer& renderer, const Rect& popupRect, std::vector<Entry>& out, int thumbnailHeight, int maxBooks) {
  out.clear();
  if (maxBooks <= 0 || thumbnailHeight <= 0) return true;

  std::vector<std::string> paths;
  paths.reserve(64);
  const uint32_t signature = walkCard(&paths, maxBooks * 4);

  const int totalCandidates = static_cast<int>(paths.size());
  emitProgress(renderer, popupRect, 0, totalCandidates);

  std::vector<ScanRecord> records;
  records.reserve(std::min<int>(totalCandidates, maxBooks));

  int processed = 0;
  for (const std::string& fullPath : paths) {
    ++processed;
    if (static_cast<int>(records.size()) >= maxBooks) {
      if (processed % kProgressUpdateInterval == 0) emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    Epub epub(fullPath, "/.crosspoint");
    // buildIfMissing=true: on a cold full-library scan most books have never been
    // opened, so their metadata cache doesn't exist yet and load(false, true)
    // would silently drop every unseen book. skipLoadingCss=true keeps the parse
    // cheap by avoiding the CSS pass a metadata-only scan never uses.
    if (!epub.load(true, true)) {
      LOG_DBG("BSC", "Skip unparseable: %s", fullPath.c_str());
      if (processed % kProgressUpdateInterval == 0) emitProgress(renderer, popupRect, processed, totalCandidates);
      continue;
    }

    // Series lives in the OPF, not in the spine cache, so it needs its own pass.
    Epub::SyncMetadata syncMetadata;
    epub.loadSyncMetadata(syncMetadata);

    ScanRecord rec;
    rec.path = fullPath;
    rec.title = epub.getTitle();
    rec.author = epub.getAuthor();
    rec.seriesName = std::move(syncMetadata.series);
    rec.seriesIndex = syncMetadata.seriesIndex;
    if (rec.title.empty()) {
      // Fall back to filename minus extension so the tile is at least
      // recognisable when an EPUB lacks <dc:title>.
      const auto slash = fullPath.find_last_of('/');
      const auto dot = fullPath.find_last_of('.');
      const size_t start = (slash == std::string::npos) ? 0 : slash + 1;
      const size_t end = (dot == std::string::npos || dot < start) ? fullPath.size() : dot;
      rec.title = fullPath.substr(start, end - start);
    }

    // generateThumbBmp short-circuits when the file already exists, so this is
    // safe to call unconditionally.
    epub.generateThumbBmp(thumbnailHeight);

    records.push_back(std::move(rec));

    if (processed % kProgressUpdateInterval == 0) emitProgress(renderer, popupRect, processed, totalCandidates);
  }
  emitProgress(renderer, popupRect, totalCandidates, totalCandidates);

  std::sort(records.begin(), records.end(), compareRecords);

  out.reserve(records.size());
  for (auto& rec : records) {
    Entry entry;
    entry.path = std::move(rec.path);
    entry.title = std::move(rec.title);
    entry.seriesName = std::move(rec.seriesName);
    entry.seriesIndex = rec.seriesIndex;
    out.push_back(std::move(entry));
  }

  const bool persisted = save(out, signature);
  LOG_DBG("BSC", "Scan complete: %d books (of %d candidates), signature %08x, persisted=%d",
          static_cast<int>(out.size()), totalCandidates, static_cast<unsigned>(signature), persisted ? 1 : 0);
  return persisted;
}

}  // namespace BookshelfCache
