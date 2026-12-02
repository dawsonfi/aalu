#pragma once

#include <cstdint>
#include <string>

class GfxRenderer;

// Drawing shared by the cover shelf and its series drill-in.
//
// Upstream has no equivalent screen, so these tiles are painted with the
// standard CrossPoint primitives (the cover bitmap, the theme brush, the UI
// fonts) -- no AALU skin glyph or chrome is carried over. What is kept is
// functional only: the cover thumbnail, the series stack count, and the
// per-book reading-progress bar.
namespace HomeRenderer {

// Height at which shelf cover thumbnails are cached. The shelf and the series
// viewer both render covers at this height, so both must pass it to
// `BookshelfCache::scan` and `SeriesGrouping::discoverSeriesMembers` -- the
// generated thumbs are only reused when the height matches.
constexpr int kThumbnailCoverHeight = 210;

// Cover thumbnail BMP path for a book on the SD card. The path is a
// deterministic function of the source file and the cache height, matching the
// thumbnails `BookshelfCache::scan` and `SeriesGrouping::discoverSeriesMembers`
// generate. The shelf cache stores only the source path, so callers recompute
// this rather than persisting the string.
std::string coverThumbPath(const std::string& bookPath, int height);

// Draws a shelf tile: the cover thumbnail centred in the slot, with offset
// "ghost" covers layered behind it and a small count badge in the top-right
// when the tile is a series stack (stackSize > 1). A missing or unreadable
// thumbnail leaves the slot blank; the label below the tile identifies the book
// either way.
void drawShelfTile(const GfxRenderer& renderer, int x, int y, int width, int height, const std::string& thumbPath,
                   int stackSize);

// Thin reading-progress bar inset at the bottom of a cover. `percent` is
// clamped to [0,100]; pass <0 to draw nothing.
void drawTileProgressBar(const GfxRenderer& renderer, int coverX, int coverY, int coverW, int coverH, int8_t percent);

}  // namespace HomeRenderer
