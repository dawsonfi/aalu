#pragma once

#include <string>
#include <vector>

#include "SeriesGrouping.h"
#include "activities/Activity.h"

// Drill-in viewer for a series stack on the shelf. Shows every book in the
// stack as a thumbnail grid; Confirm opens the highlighted book, Back returns
// to the shelf. Push-only: it never replaces the shelf, so the shelf's focus
// survives the round trip.
class SeriesViewerActivity final : public Activity {
 public:
  SeriesViewerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string seriesTitle,
                       std::vector<SeriesGrouping::SeriesBook> books)
      : Activity("SeriesViewer", renderer, mappedInput), seriesTitle(std::move(seriesTitle)), books(std::move(books)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  std::string seriesTitle;
  std::vector<SeriesGrouping::SeriesBook> books;
  int focusIndex = 0;
  // Top visible row. Auto-adjusts in loop() when focus moves past the visible
  // window so the focused tile is always on-screen.
  int scrollRow = 0;

  // Framebuffer snapshot taken right after the full grid is drawn and BEFORE
  // the focus border. On focus-only moves we restore this buffer, redraw the
  // focus border, and FAST_REFRESH -- avoiding the SD reads / BMP decodes that
  // dominate full-render cost.
  uint8_t* coverBuffer = nullptr;
  bool coverBufferStored = false;
  int lastScrollRow = -1;
  int lastFocusIndex = -1;

  static constexpr int kCols = 3;

  int rowOf(int idx) const { return idx / kCols; }
  int colOf(int idx) const { return idx % kCols; }
  int rowCount() const;
  void clampFocus();
  int visibleRows() const;
  int gridTopY() const;
  int gridBottomY() const;
  int rowStride() const;
  void clampScroll();
  void drawFocusBorder() const;

  // Sort `books` by series order and pre-load their reading progress.
  void sortAndPreload();

  bool storeCoverBuffer();
  bool restoreCoverBuffer();
  void freeCoverBuffer();

  // Long-press Back: re-discover the series from the SD card, overwrite the
  // per-series cache, and rebuild the grid.
  void runScan();

  // Push the highlighted book's reader so Back returns to this viewer.
  void openBook(const std::string& path);
};
