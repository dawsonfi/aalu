#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../Activity.h"
#include "BookshelfCache.h"
#include "components/OptionPopup.h"

// Cover-grid view of the whole library (the home "Library" entry). Every book
// on the SD card becomes a cover tile; books that share series metadata
// collapse into a single stack tile with a count badge. Backed by a persisted
// cache (BookshelfCache): the SD card is only re-walked on cold open, on a
// long-press Back refresh, when an inbound transfer has marked the library
// stale (library::isLibraryIndexDirty), or when the card no longer holds the
// books the cache was scanned from (see cardUnchanged).
class BookshelfActivity final : public Activity {
 public:
  explicit BookshelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Bookshelf", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // One renderable cell. `entryIndices[0]` is the seed (cover + label source).
  // `entryIndices.size() > 1` means a series stack: the count badge shows the
  // size and Confirm opens the series viewer.
  struct Tile {
    std::vector<int> entryIndices;
    std::string label;
    std::string thumbPath;
  };

  enum class Mode {
    Loading,  // showing the "Refreshing library…" popup; input disabled
    Grid,     // cache loaded with at least one book
    Empty,    // cache loaded but no books found on the SD card
  };

  std::vector<BookshelfCache::Entry> entries;
  std::vector<Tile> tiles;
  Mode mode = Mode::Loading;

  int focusIndex = 0;
  int scrollRow = 0;
  // Cached scroll/focus values for the framebuffer snapshot. When focus
  // changes within the same scroll window we restore the snapshot and stamp a
  // fresh focus border instead of re-decoding every cover.
  int lastScrollRow = -1;
  int lastFocusIndex = -1;

  uint8_t* coverBuffer = nullptr;
  bool coverBufferStored = false;

  // --- Lifecycle helpers ---
  void loadOrScan();
  // True when the card still holds the book set the cache was scanned from;
  // false means the caller must rescan. Walks the card at most once per boot.
  bool cardUnchanged(uint32_t cachedCardSignature);
  void runScan();
  void buildTiles();
  bool isFocusOnSeries() const;

  // --- Geometry ---
  int rowCount() const;
  int rowOf(int idx) const;
  int colOf(int idx) const;
  int visibleRows() const;
  int gridTopY() const;
  int gridBottomY() const;
  int rowStride() const;

  void clampFocus();
  void clampScroll();

  // --- Rendering ---
  void renderGrid();
  void renderEmpty();
  void drawFocusBorder() const;
  bool storeCoverBuffer();
  bool restoreCoverBuffer();
  void freeCoverBuffer();

  // --- Input handlers ---
  void openFocused();
  // The held-book menu upstream draws for a list row: Open, Delete. One rule
  // for the button hold and the touch long-press. A stack falls through to
  // openFocused(): a series is not a file, so nothing here could act on it.
  void openTileMenu(int tileIndex);
  // Tile under a logical screen point. The shelf paints its own tiles, so this
  // mirrors renderGrid()'s geometry rather than a theme helper's.
  bool tileIndexAt(int x, int y, int& tileIndex) const;
  void confirmDeleteFocused();
  void dropEntry(const std::string& path);

  OptionPopup optionPopup;
};
