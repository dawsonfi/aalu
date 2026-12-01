#pragma once

#include <optional>
#include <string>
#include <vector>

#include "components/themes/BaseTheme.h"  // for Rect

class GfxRenderer;

namespace SeriesGrouping {

// Normalised match key: lowercased ASCII, internal whitespace runs collapsed to
// a single space, outer whitespace trimmed.
std::string seriesKey(const std::string& s);

bool sameSeries(const std::string& a, const std::string& b);

bool seriesConflict(const std::string& a, const std::string& b);

std::string parentDir(const std::string& path);

// Two books group when they share a series name, or live in the same non-root
// folder without declaring conflicting series. Same-folder is the user's intent
// signal for books whose metadata is missing or inconsistent.
bool shouldGroup(const std::string& aPath, const std::string& aSeriesName, const std::string& bPath,
                 const std::string& bSeriesName);

std::string countCacheKey(const std::string& path, const std::string& seriesName);

// Series-aware book used by the SD discovery half. The shelf's
// BookshelfCache::Entry converts to and from this at the boundary, which keeps
// this translation unit free of the shelf's persistence headers.
struct SeriesBook {
  std::string path;
  std::string title;
  std::string seriesName;
  std::optional<float> seriesIndex;
};

// Read the persisted count cache from SD. Cheap; safe to call on every shelf
// entry. No-op when the file is missing.
void loadSeriesCounts();

// Returns the cached total for `key`, or -1 when not present. Counts are only
// recorded once a drill-in has actually walked the disk, so a missing entry
// means "not discovered yet" and callers fall back to a local count.
int lookupSeriesCount(const std::string& key);

// Persist `count` for `key` and update the in-memory cache. Skipped when `key`
// is empty or `count <= 0`.
void recordSeriesCount(const std::string& key, int count);

// Load the persisted book list for `key` into `outBooks`, returning true on a
// cache hit. Populated by `saveCachedBooks` after discovery runs, so callers can
// skip the SD walk when the cache exists.
bool loadCachedBooks(const std::string& key, std::vector<SeriesBook>& outBooks);

// Persist `books` as the canonical member list for `key`, overwriting any
// previous file. No-op when `key` is empty.
bool saveCachedBooks(const std::string& key, const std::vector<SeriesBook>& books);

// Augment the seed stack with every series member found on the SD card. Walks
// each unique parent folder of a seed book one level deep, parses each EPUB's
// metadata, and includes any book that would `shouldGroup()` with the first seed.
// Missing thumbnails are generated at `thumbnailHeight` so the viewer renders a
// complete grid on first open.
//
// Progress is reported by filling `popupRect` -- the caller draws the popup
// chrome. `maxBooks` caps the returned size so a folder of unrelated EPUBs
// doesn't stall the UI; the seed stack is preserved and counts toward the cap.
std::vector<SeriesBook> discoverSeriesMembers(std::vector<SeriesBook> seedBooks, GfxRenderer& renderer,
                                              const Rect& popupRect, int thumbnailHeight, int maxBooks = 100);

}  // namespace SeriesGrouping
