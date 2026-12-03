#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "components/themes/BaseTheme.h"  // for Rect

class GfxRenderer;

// Persistent cache for the shelf activity. The cache is the source of truth for
// the on-device library view -- the SD card is only walked on cold open, manual
// refresh, when an inbound transfer has marked the library stale
// (library::isLibraryIndexDirty), or when the card signature stored here no
// longer matches the card (see cardSignature; covers a book that arrived
// without any firmware writer, e.g. a card written on a PC).
//
// Storage layout:
//   /.crosspoint/bookshelf.bin v2
//     u8  version (== 2)
//     u16 count
//     u32 cardSignature (the card the scan below was made from)
//     repeat `count` records:
//       u16 + bytes : path           (required, non-empty)
//       u16 + bytes : title          (display label for single-book tiles)
//       u16 + bytes : seriesName     (empty for standalone books)
//       u8          : seriesIndex present flag
//       4 bytes     : seriesIndex     (little-endian float, only when the flag is 1)
//
// Records are written in display order (author -> seriesIndex -> title), so
// loaders never have to re-sort. Author is consumed at sort time and dropped
// from the on-device representation to keep RAM tight.
namespace BookshelfCache {

// Slim in-RAM record. The cover thumbnail path is computed on demand from
// `path`, so it is not stored.
struct Entry {
  std::string path;
  std::string title;
  std::string seriesName;
  // Nullable: the EPUB parser only accepts a finite float for calibre:series_index
  // and EPUB 3 group-position, so ordinals like "1a" parse to nothing.
  std::optional<float> seriesIndex;
};

// True iff the cache file exists on disk. Drives the cold-cache auto-scan path:
// when this returns false, the activity must scan before rendering.
bool exists();

// Signature of the book set currently on the card: a fingerprint of every
// `.epub`/`.xtc` path in enumeration order, built by walking directory entries
// only -- no book is opened. `scan` stores the signature of the card it scanned,
// so a later pass can tell whether the card still holds those books. A card whose
// directory order another writer rearranged reads as changed; that costs one
// scan and can never hide a book.
//
// The signature covers every book on the card, never a capped prefix of them, so
// it cannot disagree with itself between passes. A cache written by an older
// version has no signature and fails `load`.
uint32_t cardSignature();

// Read every record from the cache file into `out`; `signature` receives the
// card signature the cache was written with. Returns true on success (file
// present, version matches, all records parsed). On any failure the caller
// should treat the cache as cold and trigger `scan`.
bool load(std::vector<Entry>& out, uint32_t& signature);

// Overwrite the cache file with `entries` in their current order, recording
// `signature` as the card they came from. Callers must sort first; this function
// does not reorder.
bool save(const std::vector<Entry>& entries, uint32_t signature);

// Delete the cache file so the next shelf open re-scans the SD card. Idempotent.
void invalidate();

// Remove the entry whose `path` matches and rewrite the cache file. Used after
// the user deletes a book via long-press. Returns true if the path was found.
bool removeBook(const std::string& path);

// Full SD walk: enumerate every .epub/.xtc under the card, parse metadata via
// the EPUB cache path, regenerate any missing cover thumbnail at
// `thumbnailHeight`, sort, and persist to the cache file. `out` receives the
// slimmed, sorted list.
//
// `thumbnailHeight` is the cover height the shelf renders at, so the generated
// thumbs are reused instead of regenerated per frame.
//
// Progress is reported by filling `popupRect` -- the caller draws the popup
// chrome. `maxBooks` caps the result so a card with thousands of EPUBs doesn't
// hang the UI for minutes; books beyond the cap are skipped with a LOG_DBG.
//
// Records the card signature it scanned, so a later `cardSignature` can tell
// whether the cache still describes the card.
bool scan(GfxRenderer& renderer, const Rect& popupRect, std::vector<Entry>& out, int thumbnailHeight,
          int maxBooks = 300);

}  // namespace BookshelfCache
