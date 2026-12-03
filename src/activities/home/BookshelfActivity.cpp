#include "BookshelfActivity.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SeriesGrouping.h"
#include "SeriesViewerActivity.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderActivity.h"
#include "activities/reader/ReaderUtils.h"  // for GO_HOME_MS
#include "activities/util/ConfirmationActivity.h"
#include "components/HomeProgressCache.h"
#include "components/HomeRenderer.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {

// Tile geometry: 3 columns of 140x210 covers, matching the generated thumbnail
// height so no scaling happens at draw time.
constexpr int kCols = 3;
constexpr int kCellW = 160;
constexpr int kCellH = 260;
constexpr int kCoverW = 140;
constexpr int kCoverH = 210;
constexpr int kCoverPadTop = 8;
constexpr int kLabelGap = 6;
constexpr int kFooterSafeMargin = 10;
constexpr int kMaxBookshelfBooks = 300;

// True when two entries belong in the same shelf tile. The shelf shows the
// whole library, so we ONLY group by explicit series metadata -- the
// folder-fallback used by Home would collapse hundreds of standalone books in
// one folder into a single giant stack.
bool entriesGroup(const BookshelfCache::Entry& a, const BookshelfCache::Entry& b) {
  return SeriesGrouping::sameSeries(a.seriesName, b.seriesName);
}

// Label for a series stack. Stacks are only formed when the seed shares a
// non-empty seriesName with every member, so the name is always available.
std::string stackLabel(const BookshelfCache::Entry& seed) { return seed.seriesName; }

}  // namespace

void BookshelfActivity::onEnter() {
  Activity::onEnter();
  loadOrScan();
  requestUpdate();
}

void BookshelfActivity::onExit() {
  Activity::onExit();
  freeCoverBuffer();
  HomeProgressCache::getInstance().clear();
  entries.clear();
  tiles.clear();
  tiles.shrink_to_fit();
  entries.shrink_to_fit();
}

void BookshelfActivity::loadOrScan() {
  // A book that arrived while the shelf was closed leaves the retained library
  // state stale: every inbound transfer (OPDS, the web server, WebDAV, a
  // plugin) calls library::markLibraryIndexDirty. Upstream rebuilds its index on
  // entry for exactly this reason; the shelf must do the same or a downloaded
  // book stays invisible until the user asks for a refresh. The marker is one
  // stat, so an unchanged card still hits the cache without a walk.
  //
  // The marker is not the only way a book can arrive (see cardUnchanged), so the
  // cache is only reused while the card still holds the books it names.
  uint32_t cachedCardSignature = 0;
  if (!library::isLibraryIndexDirty() && BookshelfCache::exists() &&
      BookshelfCache::load(entries, cachedCardSignature) && cardUnchanged(cachedCardSignature)) {
    buildTiles();
    mode = entries.empty() ? Mode::Empty : Mode::Grid;
    return;
  }

  // Cold cache or a stale library: scan synchronously. Show the popup first so
  // the user knows something is happening before we start hitting the SD card.
  runScan();
}

bool BookshelfActivity::cardUnchanged(const uint32_t cachedCardSignature) {
  // A book can reach the card with no firmware writer running at all: the card
  // written in a PC's card reader, or rewritten by the host during a USB Drive
  // session (the device reboots when one ends, so the next shelf entry is
  // already in a new boot). Neither leaves the dirty marker, and neither can be
  // noticed from one directory's metadata -- this filesystem's directory
  // timestamps are only as good as the writer that set them, and the firmware
  // sets none of its own. So the card's book set is walked and compared against
  // the one the cache was scanned from.
  //
  // Both ways in require the device to have been off, so once per boot is
  // enough, and the walk (directory entries only -- no book is opened) stays off
  // the cost of the other entries.
  static bool probedThisBoot = false;
  if (probedThisBoot) return true;
  probedThisBoot = true;

  const uint32_t signature = BookshelfCache::cardSignature();
  if (signature == cachedCardSignature) return true;
  LOG_DBG("HOME", "Card changed since the shelf was cached (%08x -> %08x); rescanning",
          static_cast<unsigned>(cachedCardSignature), static_cast<unsigned>(signature));
  return false;
}

void BookshelfActivity::runScan() {
  mode = Mode::Loading;
  freeCoverBuffer();
  lastScrollRow = -1;
  lastFocusIndex = -1;

  renderer.clearScreen();
  Rect popupRect = GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
  GUI.fillPopupProgress(renderer, popupRect, 0);
  renderer.displayBuffer();

  // Refresh the retained index too when the transfer that got us here marked it
  // stale. Upstream's own on-entry rebuild clears the marker; without it the
  // shelf would re-walk on every entry, and the cover-grid home (which reads
  // this index) would keep serving the book list from before the download.
  if (library::isLibraryIndexDirty()) {
    library::BuildStats stats;
    if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0)) {
      LOG_ERR("HOME", "library index rebuild failed; shelf scan continues");
    }
  }

  entries.clear();
  BookshelfCache::scan(renderer, popupRect, entries, HomeRenderer::kThumbnailCoverHeight, kMaxBookshelfBooks);
  buildTiles();

  focusIndex = 0;
  scrollRow = 0;
  mode = entries.empty() ? Mode::Empty : Mode::Grid;
}

void BookshelfActivity::buildTiles() {
  tiles.clear();
  tiles.reserve(entries.size());

  const int n = static_cast<int>(entries.size());
  std::vector<uint8_t> consumed(n, 0);

  for (int i = 0; i < n; ++i) {
    if (consumed[i]) continue;
    Tile tile;
    tile.entryIndices.push_back(i);
    consumed[i] = 1;

    // Greedy forward scan: the cache is sorted by author -> series -> index, so
    // every member of a group sits in a contiguous run. Absorb adjacent entries
    // that still group with the seed, stop on the first non-grouping entry.
    for (int j = i + 1; j < n; ++j) {
      if (consumed[j]) continue;
      if (!entriesGroup(entries[i], entries[j])) break;
      tile.entryIndices.push_back(j);
      consumed[j] = 1;
    }

    const BookshelfCache::Entry& seed = entries[tile.entryIndices.front()];
    tile.label = tile.entryIndices.size() > 1 ? stackLabel(seed) : seed.title;
    tile.thumbPath = HomeRenderer::coverThumbPath(seed.path, HomeRenderer::kThumbnailCoverHeight);
    tiles.push_back(std::move(tile));
  }

  LOG_DBG("BSH", "buildTiles: %d entries -> %zu tiles", n, tiles.size());
}

bool BookshelfActivity::isFocusOnSeries() const {
  if (tiles.empty()) return false;
  const int idx = std::clamp(focusIndex, 0, static_cast<int>(tiles.size()) - 1);
  return tiles[idx].entryIndices.size() > 1;
}

int BookshelfActivity::rowCount() const { return (static_cast<int>(tiles.size()) + kCols - 1) / kCols; }

int BookshelfActivity::rowOf(int idx) const { return idx / kCols; }

int BookshelfActivity::colOf(int idx) const { return idx % kCols; }

int BookshelfActivity::gridTopY() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
}

int BookshelfActivity::gridBottomY() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - kFooterSafeMargin;
}

int BookshelfActivity::visibleRows() const {
  const int avail = gridBottomY() - gridTopY();
  if (avail <= 0) return 0;
  const int titleLineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentH = kCoverPadTop + kCoverH + kLabelGap + titleLineH * 2;
  const int rows = avail / contentH;
  return rows < 1 ? 1 : rows;
}

int BookshelfActivity::rowStride() const {
  const int avail = gridBottomY() - gridTopY();
  const int vis = visibleRows();
  if (vis <= 0) return kCellH;
  const int titleLineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentH = kCoverPadTop + kCoverH + kLabelGap + titleLineH * 2;
  const int even = avail / vis;
  return even > contentH ? even : contentH;
}

bool BookshelfActivity::tileIndexAt(const int x, const int y, int& tileIndex) const {
  if (tiles.empty()) return false;

  const int gridTop = gridTopY();
  if (y < gridTop || y >= gridBottomY()) return false;
  const int screenW = renderer.getScreenWidth();
  const int gridLeft = (screenW - kCols * kCellW) / 2;
  if (x < gridLeft || x >= gridLeft + kCols * kCellW) return false;

  const int stride = rowStride();
  const int row = (y - gridTop) / stride;
  if (row < 0 || row >= rowCount()) return false;
  // A row's stride carries the gap to the row below it: the uncovered band
  // between two rows belongs to neither tile.
  const int contentH = kCoverPadTop + kCoverH + kLabelGap + renderer.getLineHeight(UI_10_FONT_ID) * 2;
  if (y - gridTop - row * stride >= contentH) return false;

  const int index = (scrollRow + row) * kCols + (x - gridLeft) / kCellW;
  if (index < 0 || index >= static_cast<int>(tiles.size())) return false;
  tileIndex = index;
  return true;
}

void BookshelfActivity::clampFocus() {
  const int total = static_cast<int>(tiles.size());
  if (total == 0) {
    focusIndex = 0;
    return;
  }
  if (focusIndex >= total) focusIndex = total - 1;
  if (focusIndex < 0) focusIndex = 0;
}

void BookshelfActivity::clampScroll() {
  const int rows = rowCount();
  const int vis = visibleRows();
  if (rows <= vis) {
    scrollRow = 0;
    return;
  }
  const int focusRow = rowOf(focusIndex);
  if (focusRow < scrollRow) scrollRow = focusRow;
  if (focusRow >= scrollRow + vis) scrollRow = focusRow - vis + 1;
  if (scrollRow < 0) scrollRow = 0;
  if (scrollRow > rows - vis) scrollRow = rows - vis;
}

void BookshelfActivity::loop() {
  if (mode == Mode::Loading) return;

  // The options menu owns input while it is up, Back included.
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  // Long-press Back = re-scan. Short-press Back = goHome.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mappedInput.getHeldTime() >= ReaderUtils::GO_HOME_MS) {
      runScan();
      requestUpdate(true);
      return;
    }
    onGoHome();
    return;
  }

  if (mode != Mode::Grid) return;

  const int total = static_cast<int>(tiles.size());
  bool changed = false;

  // Touch: holding a cover is the button board's held Confirm. The shelf paints
  // its own tiles, so the hit-test mirrors renderGrid()'s geometry.
  int touchX = 0;
  int touchY = 0;
  if (mappedInput.wasScreenLongPress(touchX, touchY)) {
    int tile = -1;
    if (tileIndexAt(touchX, touchY, tile)) {
      focusIndex = tile;
      clampScroll();
      openTileMenu(tile);
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    // Long-press Confirm opens the book options; it used to delete the book
    // outright, with a stack falling through to short-press semantics (drill
    // in), which openTileMenu keeps.
    if (mappedInput.getHeldTime() >= ReaderUtils::GO_HOME_MS) {
      openTileMenu(focusIndex);
      return;
    }
    openFocused();
    return;
  }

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
  }

  if (changed) {
    clampScroll();
    requestUpdate();
  }
}

void BookshelfActivity::openFocused() {
  if (tiles.empty()) return;
  clampFocus();
  const Tile& tile = tiles[focusIndex];

  const std::string seedPath = entries[tile.entryIndices.front()].path;
  if (!Storage.exists(seedPath.c_str())) {
    // The tile outlived its file; drop it and rebuild the grid in place.
    dropEntry(seedPath);
    return;
  }

  if (tile.entryIndices.size() > 1) {
    // Series stack: drill in with the members the shelf already grouped. The
    // viewer re-discovers from the SD card on open, so this seed list only has
    // to be a valid starting point.
    std::vector<SeriesGrouping::SeriesBook> books;
    books.reserve(tile.entryIndices.size());
    for (int idx : tile.entryIndices) {
      const BookshelfCache::Entry& e = entries[idx];
      books.push_back(SeriesGrouping::SeriesBook{e.path, e.title, e.seriesName, e.seriesIndex});
    }
    auto viewer = makeUniqueNoThrow<SeriesViewerActivity>(renderer, mappedInput, tile.label, std::move(books));
    if (!viewer) {
      LOG_ERR("BSH", "OOM: series viewer");
      return;
    }
    freeCoverBuffer();
    activityManager.pushActivity(std::move(viewer));
    return;
  }

  auto reader = ReaderActivity::create(renderer, mappedInput, seedPath, /*allowFastInitialRefresh=*/false);
  if (!reader) return;
  freeCoverBuffer();
  startActivityForResult(std::move(reader), nullptr);
}

void BookshelfActivity::dropEntry(const std::string& path) {
  BookshelfCache::removeBook(path);
  auto it =
      std::find_if(entries.begin(), entries.end(), [&](const BookshelfCache::Entry& e) { return e.path == path; });
  if (it != entries.end()) entries.erase(it);
  buildTiles();

  if (entries.empty()) {
    mode = Mode::Empty;
    focusIndex = 0;
    scrollRow = 0;
  } else if (focusIndex >= static_cast<int>(tiles.size())) {
    focusIndex = static_cast<int>(tiles.size()) - 1;
  }
  freeCoverBuffer();
  lastScrollRow = -1;
  lastFocusIndex = -1;
  requestUpdate(true);
}

void BookshelfActivity::openTileMenu(const int tileIndex) {
  if (tileIndex < 0 || tileIndex >= static_cast<int>(tiles.size())) return;
  focusIndex = tileIndex;
  // A stack is a series, not a file: the shelf cannot say which member the
  // reader meant, and upstream has no series to copy a delete form from. It
  // keeps the drill-in it had before the menu existed.
  if (tiles[tileIndex].entryIndices.size() > 1) {
    openFocused();
    return;
  }

  const BookshelfCache::Entry& entry = entries[static_cast<size_t>(tiles[tileIndex].entryIndices.front())];
  const char* TILE_OPTIONS[] = {tr(STR_OPEN), tr(STR_DELETE)};
  optionPopup.show(tr(STR_LIBRARY), entry.title.c_str(), TILE_OPTIONS, 2, /*currentIndex=*/0, [this](const int choice) {
    if (choice == 0) {
      openFocused();
    } else if (choice == 1) {
      confirmDeleteFocused();
    }
  });
  requestUpdate();
}

void BookshelfActivity::confirmDeleteFocused() {
  if (tiles.empty()) return;
  if (isFocusOnSeries()) return;
  const Tile& tile = tiles[focusIndex];
  const std::string path = entries[tile.entryIndices.front()].path;
  const std::string title = entries[tile.entryIndices.front()].title;

  auto handler = [this, path](const ActivityResult& res) {
    if (res.isCancelled) {
      requestUpdate(true);
      return;
    }
    LOG_DBG("BSH", "Deleting %s", path.c_str());
    // Clear the per-book cache directory (cover, sections, progress) so a
    // re-add of the same file gets a fresh cache, then remove the EPUB and
    // patch the bookshelf cache so the tile vanishes from the grid.
    if (FsHelpers::hasEpubExtension(path)) {
      Epub(path, "/.crosspoint").clearCache();
    }
    Storage.remove(path.c_str());
    dropEntry(path);
  };

  auto confirmation =
      makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM), title);
  if (!confirmation) {
    LOG_ERR("BSH", "OOM: delete confirmation");
    return;
  }
  startActivityForResult(std::move(confirmation), std::move(handler));
}

void BookshelfActivity::render(RenderLock&&) {
  // The options menu draws over the grid it was opened from, in this frame's
  // framebuffer; no clear.
  if (optionPopup.processRender(renderer, mappedInput)) return;

  if (mode == Mode::Loading) {
    // Popup is already on-screen from runScan(); just leave it.
    renderer.displayBuffer();
    return;
  }

  if (mode == Mode::Empty) {
    renderEmpty();
    return;
  }

  renderGrid();
}

void BookshelfActivity::renderEmpty() {
  renderer.clearScreen();

  const int screenW = renderer.getScreenWidth();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, screenW, metrics.headerHeight}, tr(STR_LIBRARY));

  // Wrap the message so it doesn't get truncated on narrow orientations.
  const int contentY = renderer.getScreenHeight() / 2 - renderer.getLineHeight(UI_12_FONT_ID);
  const std::vector<std::string> lines =
      renderer.wrappedText(UI_12_FONT_ID, tr(STR_LIBRARY_EMPTY), screenW - 40, /*maxLines=*/3);
  int y = contentY;
  for (const auto& line : lines) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
    y += renderer.getLineHeight(UI_12_FONT_ID) + 4;
  }

  const auto labels = mappedInput.mapLabels(tr(STR_HOME), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}

void BookshelfActivity::renderGrid() {
  clampFocus();
  clampScroll();

  // Focus-only fast path: same scroll window, just stamp the new focus border
  // on top of the cached snapshot.
  if (coverBufferStored && scrollRow == lastScrollRow && restoreCoverBuffer()) {
    drawFocusBorder();
    lastFocusIndex = focusIndex;
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  const int screenW = renderer.getScreenWidth();
  const auto& metrics = UITheme::getInstance().getMetrics();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, screenW, metrics.headerHeight}, tr(STR_LIBRARY));

  const int gridTop = gridTopY();
  const int gridWidth = kCols * kCellW;
  const int gridLeft = (screenW - gridWidth) / 2;
  const int vis = visibleRows();

  const int total = static_cast<int>(tiles.size());
  for (int i = 0; i < total; ++i) {
    const int row = rowOf(i);
    if (row < scrollRow || row >= scrollRow + vis) continue;
    const int col = colOf(i);
    const int cellX = gridLeft + col * kCellW;
    const int cellY = gridTop + (row - scrollRow) * rowStride();

    const int coverX = cellX + (kCellW - kCoverW) / 2;
    const int coverY = cellY + kCoverPadTop;
    const Tile& tile = tiles[i];
    HomeRenderer::drawShelfTile(renderer, coverX, coverY, kCoverW, kCoverH, tile.thumbPath,
                                static_cast<int>(tile.entryIndices.size()));

    // Individual books get the reading-progress bar; series stacks show their
    // count badge only. Progress is looked up lazily for the visible tile so
    // the shelf never parses book.bin for all books.
    if (tile.entryIndices.size() == 1) {
      const std::string& bookPath = entries[tile.entryIndices.front()].path;
      HomeProgressCache::getInstance().loadProgressFor(bookPath);
      HomeRenderer::drawTileProgressBar(renderer, coverX, coverY, kCoverW, kCoverH,
                                        HomeProgressCache::getInstance().getProgress(bookPath));
    }

    // 2-line wrapped title under the cover (or series name for stacks).
    const int labelY = coverY + kCoverH + kLabelGap;
    const int labelMaxW = kCellW - 8;
    const int titleLineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const std::vector<std::string> titleLines =
        renderer.wrappedText(UI_10_FONT_ID, tile.label.c_str(), labelMaxW, /*maxLines=*/2);
    int lineY = labelY;
    for (const auto& line : titleLines) {
      const int titleW = renderer.getTextWidth(UI_10_FONT_ID, line.c_str());
      renderer.drawText(UI_10_FONT_ID, cellX + (kCellW - titleW) / 2, lineY, line.c_str());
      lineY += titleLineHeight;
    }
  }

  // Scroll affordances on the right edge so the user knows when more rows
  // exist above or below the visible window.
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

  const auto labels = mappedInput.mapLabels(tr(STR_HOME), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Snapshot pre-focus framebuffer so focus-only moves restore + stamp.
  coverBufferStored = storeCoverBuffer();
  lastScrollRow = scrollRow;
  lastFocusIndex = focusIndex;

  drawFocusBorder();

  renderer.displayBuffer();
}

void BookshelfActivity::drawFocusBorder() const {
  if (tiles.empty()) return;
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

bool BookshelfActivity::storeCoverBuffer() {
  uint8_t* fb = renderer.getFrameBuffer();
  if (fb == nullptr) return false;
  const size_t sz = renderer.getBufferSize();
  if (sz == 0) return false;
  if (coverBuffer == nullptr) {
    coverBuffer = static_cast<uint8_t*>(malloc(sz));
    if (coverBuffer == nullptr) {
      LOG_ERR("BSH", "coverBuffer malloc failed: %u bytes", static_cast<unsigned>(sz));
      return false;
    }
  }
  std::memcpy(coverBuffer, fb, sz);
  return true;
}

bool BookshelfActivity::restoreCoverBuffer() {
  if (coverBuffer == nullptr) return false;
  uint8_t* fb = renderer.getFrameBuffer();
  if (fb == nullptr) return false;
  const size_t sz = renderer.getBufferSize();
  if (sz == 0) return false;
  std::memcpy(fb, coverBuffer, sz);
  return true;
}

void BookshelfActivity::freeCoverBuffer() {
  if (coverBuffer != nullptr) {
    free(coverBuffer);
    coverBuffer = nullptr;
  }
  coverBufferStored = false;
}
