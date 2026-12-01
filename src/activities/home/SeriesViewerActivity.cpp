#include "SeriesViewerActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderActivity.h"
#include "activities/reader/ReaderUtils.h"  // for GO_HOME_MS
#include "components/HomeProgressCache.h"
#include "components/HomeRenderer.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {

// Same tile geometry as the shelf so the drill-in reads as the same component.
constexpr int kCellW = 160;
constexpr int kCellH = 260;
constexpr int kCoverW = 140;
constexpr int kCoverH = 210;
constexpr int kCoverPadTop = 8;
constexpr int kLabelGap = 6;
constexpr int kFooterSafeMargin = 10;

// Sort key: integer-by-100 so 1.5 sorts after 1.0 and before 2.0. Falls back to
// the first integer in the filename, then INT_MAX so unkeyed books drift to the
// end. Filename is the tiebreaker.
std::pair<long, std::string> orderKeyFor(const SeriesGrouping::SeriesBook& book) {
  const auto slash = book.path.find_last_of('/');
  const std::string name = (slash == std::string::npos) ? book.path : book.path.substr(slash + 1);

  long key = 0x7FFFFFFFL;
  if (book.seriesIndex.has_value()) {
    key = static_cast<long>(*book.seriesIndex * 100.0f);
  } else {
    size_t i = 0;
    while (i < name.size() && (name[i] < '0' || name[i] > '9')) ++i;
    if (i < name.size()) {
      long n = 0;
      while (i < name.size() && name[i] >= '0' && name[i] <= '9') {
        n = n * 10 + (name[i] - '0');
        ++i;
        if (n > 1000000) break;
      }
      key = n * 100;
    }
  }
  return {key, name};
}

}  // namespace

void SeriesViewerActivity::sortAndPreload() {
  std::sort(books.begin(), books.end(), [](const SeriesGrouping::SeriesBook& a, const SeriesGrouping::SeriesBook& b) {
    return orderKeyFor(a) < orderKeyFor(b);
  });
  for (const auto& b : books) {
    HomeProgressCache::getInstance().loadProgressFor(b.path);
  }
}

void SeriesViewerActivity::onEnter() {
  Activity::onEnter();
  focusIndex = 0;
  scrollRow = 0;
  freeCoverBuffer();
  lastScrollRow = -1;
  lastFocusIndex = -1;
  sortAndPreload();
  requestUpdate();
}

void SeriesViewerActivity::onExit() {
  freeCoverBuffer();
  Activity::onExit();
}

void SeriesViewerActivity::runScan() {
  if (books.empty()) return;
  const std::string key = SeriesGrouping::countCacheKey(books[0].path, books[0].seriesName);

  Rect popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  GUI.fillPopupProgress(renderer, popupRect, 0);

  // The current stack is the seed; discovery walks each member's folder and
  // merges any further books that shouldGroup() with it, then persists the
  // result over the previous cache.
  books =
      SeriesGrouping::discoverSeriesMembers(std::move(books), renderer, popupRect, HomeRenderer::kThumbnailCoverHeight);
  SeriesGrouping::saveCachedBooks(key, books);

  focusIndex = 0;
  scrollRow = 0;
  freeCoverBuffer();
  lastScrollRow = -1;
  lastFocusIndex = -1;
  sortAndPreload();
  requestUpdate();
}

void SeriesViewerActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    // Long-press Back re-scans the series; short-press pops the viewer.
    if (mappedInput.getHeldTime() >= ReaderUtils::GO_HOME_MS) {
      runScan();
      return;
    }
    activityManager.popActivity();
    return;
  }
  if (books.empty()) return;

  const int total = static_cast<int>(books.size());
  bool changed = false;

  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    if (focusIndex > 0) {
      --focusIndex;
      changed = true;
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    if (focusIndex < total - 1) {
      ++focusIndex;
      changed = true;
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    if (focusIndex - kCols >= 0) {
      focusIndex -= kCols;
      changed = true;
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    if (focusIndex + kCols < total) {
      focusIndex += kCols;
      changed = true;
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openBook(books[focusIndex].path);
    return;
  }

  if (changed) {
    clampScroll();
    requestUpdate();
  }
}

void SeriesViewerActivity::openBook(const std::string& path) {
  auto reader = ReaderActivity::create(renderer, mappedInput, path, /*allowFastInitialRefresh=*/false);
  if (!reader) return;
  // Release the ~48 KB framebuffer snapshot before the reader takes the heap; render() rebuilds it on
  // return.
  freeCoverBuffer();
  startActivityForResult(std::move(reader), nullptr);
}

int SeriesViewerActivity::rowCount() const { return (static_cast<int>(books.size()) + kCols - 1) / kCols; }

void SeriesViewerActivity::clampFocus() {
  const int total = static_cast<int>(books.size());
  if (total == 0) {
    focusIndex = 0;
    return;
  }
  if (focusIndex >= total) focusIndex = total - 1;
  if (focusIndex < 0) focusIndex = 0;
}

int SeriesViewerActivity::gridTopY() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
}

int SeriesViewerActivity::gridBottomY() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - kFooterSafeMargin;
}

int SeriesViewerActivity::visibleRows() const {
  const int avail = gridBottomY() - gridTopY();
  if (avail <= 0) return 0;
  const int titleLineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentH = kCoverPadTop + kCoverH + kLabelGap + titleLineH * 2;
  const int rows = avail / contentH;
  return rows < 1 ? 1 : rows;
}

int SeriesViewerActivity::rowStride() const {
  const int avail = gridBottomY() - gridTopY();
  const int vis = visibleRows();
  if (vis <= 0) return kCellH;
  const int titleLineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentH = kCoverPadTop + kCoverH + kLabelGap + titleLineH * 2;
  const int even = avail / vis;
  return even > contentH ? even : contentH;
}

void SeriesViewerActivity::clampScroll() {
  const int rows = rowCount();
  const int vis = visibleRows();
  if (rows <= vis) {
    scrollRow = 0;
    return;
  }
  // Keep the focused tile inside the visible window.
  const int focusRow = rowOf(focusIndex);
  if (focusRow < scrollRow) scrollRow = focusRow;
  if (focusRow >= scrollRow + vis) scrollRow = focusRow - vis + 1;
  if (scrollRow < 0) scrollRow = 0;
  if (scrollRow > rows - vis) scrollRow = rows - vis;
}

void SeriesViewerActivity::render(RenderLock&&) {
  clampFocus();
  clampScroll();

  // Focus-only fast path: if the cached snapshot still matches the visible
  // rows, restore it and stamp the new focus border instead of re-reading and
  // decoding every cover from the SD card.
  if (coverBufferStored && scrollRow == lastScrollRow && restoreCoverBuffer()) {
    drawFocusBorder();
    lastFocusIndex = focusIndex;
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  const int screenW = renderer.getScreenWidth();
  const auto& metrics = UITheme::getInstance().getMetrics();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, screenW, metrics.headerHeight}, seriesTitle.c_str());

  const int gridTop = gridTopY();
  const int gridWidth = kCols * kCellW;
  const int gridLeft = (screenW - gridWidth) / 2;
  const int vis = visibleRows();

  const int total = static_cast<int>(books.size());
  for (int i = 0; i < total; ++i) {
    const int row = rowOf(i);
    if (row < scrollRow || row >= scrollRow + vis) continue;
    const int col = colOf(i);
    const int cellX = gridLeft + col * kCellW;
    const int cellY = gridTop + (row - scrollRow) * rowStride();

    const int coverX = cellX + (kCellW - kCoverW) / 2;
    const int coverY = cellY + kCoverPadTop;
    const std::string thumbPath = HomeRenderer::coverThumbPath(books[i].path, HomeRenderer::kThumbnailCoverHeight);
    HomeRenderer::drawShelfTile(renderer, coverX, coverY, kCoverW, kCoverH, thumbPath, /*stackSize=*/1);
    HomeRenderer::drawTileProgressBar(renderer, coverX, coverY, kCoverW, kCoverH,
                                      HomeProgressCache::getInstance().getProgress(books[i].path));

    // Title under the cover, wrapped to at most 2 lines and centred.
    const int labelY = coverY + kCoverH + kLabelGap;
    const int labelMaxW = kCellW - 8;
    const int titleLineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const std::vector<std::string> titleLines =
        renderer.wrappedText(UI_10_FONT_ID, books[i].title.c_str(), labelMaxW, /*maxLines=*/2);
    int lineY = labelY;
    for (const auto& line : titleLines) {
      const int titleW = renderer.getTextWidth(UI_10_FONT_ID, line.c_str());
      renderer.drawText(UI_10_FONT_ID, cellX + (kCellW - titleW) / 2, lineY, line.c_str());
      lineY += titleLineHeight;
    }
  }

  // Scroll affordances on the right edge.
  constexpr int kArrowHalf = 6;
  constexpr int kArrowH = 8;
  const int arrowCx = screenW - kArrowHalf - 8;
  const int rows = rowCount();
  if (scrollRow > 0) {
    const int baseY = gridTop - 4;
    const int tipY = baseY - kArrowH;
    const int x[3] = {arrowCx, arrowCx + kArrowHalf, arrowCx - kArrowHalf};
    const int y[3] = {tipY, baseY, baseY};
    renderer.fillPolygon(x, y, 3, true);
  }
  if (scrollRow + vis < rows) {
    const int baseY = gridBottomY() + 2;
    const int tipY = baseY + kArrowH;
    const int x[3] = {arrowCx - kArrowHalf, arrowCx + kArrowHalf, arrowCx};
    const int y[3] = {baseY, baseY, tipY};
    renderer.fillPolygon(x, y, 3, true);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Snapshot before the focus border so focus-only moves restore + stamp.
  coverBufferStored = storeCoverBuffer();
  lastScrollRow = scrollRow;
  lastFocusIndex = focusIndex;

  drawFocusBorder();

  renderer.displayBuffer();
}

void SeriesViewerActivity::drawFocusBorder() const {
  if (books.empty()) return;
  const int screenW = renderer.getScreenWidth();
  const int gridTop = gridTopY();
  const int gridWidth = kCols * kCellW;
  const int gridLeft = (screenW - gridWidth) / 2;
  const int row = rowOf(focusIndex);
  const int col = colOf(focusIndex);
  const int cellX = gridLeft + col * kCellW;
  const int cellY = gridTop + (row - scrollRow) * rowStride();
  const int coverX = cellX + (kCellW - kCoverW) / 2;
  const int coverY = cellY + kCoverPadTop;
  renderer.drawRoundedRect(coverX - 2, coverY - 2, kCoverW + 4, kCoverH + 4, 2, 6, true);
}

bool SeriesViewerActivity::storeCoverBuffer() {
  uint8_t* fb = renderer.getFrameBuffer();
  if (fb == nullptr) return false;
  const size_t sz = renderer.getBufferSize();
  if (sz == 0) return false;
  if (coverBuffer == nullptr) {
    coverBuffer = static_cast<uint8_t*>(malloc(sz));
    if (coverBuffer == nullptr) {
      LOG_ERR("SVW", "coverBuffer malloc failed: %u bytes", static_cast<unsigned>(sz));
      return false;
    }
  }
  std::memcpy(coverBuffer, fb, sz);
  return true;
}

bool SeriesViewerActivity::restoreCoverBuffer() {
  if (coverBuffer == nullptr) return false;
  uint8_t* fb = renderer.getFrameBuffer();
  if (fb == nullptr) return false;
  const size_t sz = renderer.getBufferSize();
  if (sz == 0) return false;
  std::memcpy(fb, coverBuffer, sz);
  return true;
}

void SeriesViewerActivity::freeCoverBuffer() {
  if (coverBuffer != nullptr) {
    free(coverBuffer);
    coverBuffer = nullptr;
  }
  coverBufferStored = false;
}
