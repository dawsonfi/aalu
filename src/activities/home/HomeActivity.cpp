#include "HomeActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Memory.h>
#include <Txt.h>
#include <Utf8.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "SeriesGrouping.h"
#include "SeriesViewerActivity.h"
#include "components/HomeProgressCache.h"
#include "components/HomeRenderer.h"
#include "components/UITheme.h"
#include "components/themes/aalu-carousel/AaluCarouselLayout.h"
#include "fontIds.h"
#include "util/BookProgress.h"

int HomeActivity::getMenuItemCount() const {
  int count = 4;  // File Browser, Library, File transfer, Settings
  if (!recentBooks.empty()) {
    count += recentBooks.size();
  }
  if (slotItem() != HomeMenuItem::NONE) {
    count++;
  }
  return count;
}

int HomeActivity::homeMenuItems(const char** labels, UIIcon* icons) const {
  int count = 0;
  labels[count] = tr(STR_BROWSE_FILES);
  icons[count++] = Folder;
  labels[count] = tr(STR_LIBRARY);
  icons[count++] = Library;
  if (slotItem() != HomeMenuItem::NONE) {
    labels[count] = hasPlugins ? tr(STR_PLUGINS) : tr(STR_OPDS_BROWSER);
    icons[count++] = hasPlugins ? Plugins : Book;
  }
  labels[count] = tr(STR_FILE_TRANSFER);
  icons[count++] = Transfer;
  labels[count] = tr(STR_SETTINGS_TITLE);
  icons[count++] = Settings;
  if (UITheme::getInstance().getMetrics().homeContinueReadingInMenu && !recentBooks.empty()) {
    // Leads the menu, matching where the classic list inserts it.
    for (int i = count; i > 0; --i) {
      labels[i] = labels[i - 1];
      icons[i] = icons[i - 1];
    }
    labels[0] = tr(STR_CONTINUE_READING);
    icons[0] = Book;
    ++count;
  }
  return count;
}

void HomeActivity::activateMenuItem(const int menuIndex) {
  switch (indexToMenuItem(menuIndex, slotItem())) {
    case HomeMenuItem::FILE_BROWSER:
      onFileBrowserOpen();
      break;
    case HomeMenuItem::LIBRARY:
      onLibraryOpen();
      break;
    case HomeMenuItem::PLUGINS:
      onPluginsOpen();
      break;
    case HomeMenuItem::OPDS_BROWSER:
      onOpdsBrowserOpen();
      break;
    case HomeMenuItem::FILE_TRANSFER:
      onFileTransferOpen();
      break;
    case HomeMenuItem::SETTINGS_MENU:
      onSettingsOpen();
      break;
    default:
      break;
  }
}

bool HomeActivity::isFlatHome() const { return UITheme::getInstance().getTheme().homeLayout() == HomeLayout::Flat; }

bool HomeActivity::isCarouselHome() const {
  return UITheme::getInstance().getTheme().homeLayout() == HomeLayout::Carousel;
}

void HomeActivity::loadRecentBooks(int maxBooks) {
  recentBooks.clear();
  const auto& books = RECENT_BOOKS.getBooks();
  recentBooks.reserve(coverGridUi ? maxBooks : std::min(static_cast<int>(books.size()), maxBooks));

  for (const RecentBook& book : books) {
    // Limit to maximum number of recent books
    if (recentBooks.size() >= maxBooks) {
      break;
    }

    // Skip if file no longer exists
    if (RecentBooksStore::isMissing(book)) {
      continue;
    }

    recentBooks.push_back(book);
  }
}

void HomeActivity::fillCoverGridFromLibrary() {
  if (recentBooks.size() >= CoverGridHomeUi::MAX_BOOKS) return;
  // Keep the index and record together off the task stack; reuse for every row.
  struct LibraryReader {
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };
  auto reader = makeUniqueNoThrow<LibraryReader>();
  if (!reader) {
    LOG_ERR("HOME", "OOM: library index");
    return;
  }
  auto& index = reader->index;
  auto& record = reader->record;
  if (!index.open(library::libraryIndexPath())) {
    index.close();
    GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
    library::BuildStats stats;
    if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0) ||
        !index.open(library::libraryIndexPath())) {
      LOG_ERR("HOME", "Cannot populate cover grid from library");
      return;
    }
  }
  for (uint16_t row = 0; row < index.bookCount() && recentBooks.size() < CoverGridHomeUi::MAX_BOOKS; ++row) {
    RecentBook book;
    if (!index.readRecord(index.ordinalForRow(library::SortOrder::RecentDesc, row), record) ||
        !index.readPath(record, book.path))
      continue;
    if (std::any_of(recentBooks.begin(), recentBooks.end(),
                    [&](const RecentBook& existing) { return existing.path == book.path; }) ||
        RecentBooksStore::isMissing(book))
      continue;
    if (!index.readTitle(record, book.title) && !index.readName(record, book.title)) continue;
    index.readAuthor(record, book.author);
    if (index.ioFailed()) break;
    recentBooks.push_back(std::move(book));
  }
}

void HomeActivity::resolveGridCoverPaths() {
  for (auto& book : recentBooks) {
    if (!book.coverBmpPath.empty()) continue;
    // Constructors only derive cache paths; no metadata parsing or image generation.
    // Keep these large objects off the task stack and release each before the next book.
    if (FsHelpers::hasReflowableBookExtension(book.path)) {
      auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
      if (!epub) {
        LOG_ERR("HOME", "OOM: EPUB thumbnail path");
        continue;
      }
      book.coverBmpPath = epub->getThumbBmpPath();
    } else if (FsHelpers::hasXtcExtension(book.path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
      if (!xtc) {
        LOG_ERR("HOME", "OOM: XTC thumbnail path");
        continue;
      }
      book.coverBmpPath = xtc->getThumbBmpPath();
    }
  }
}

void HomeActivity::loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect) {
  if (!book.coverBmpPath.empty() && Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, height).c_str()))
    return;

  const auto showLoadingOnce = [&] {
    if (showingLoading) return;
    showingLoading = true;
    popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    GUI.fillPopupProgress(renderer, popupRect, 0);
  };

  // Only one parser lives at a time; EPUB/XTC objects exceed the stack budget.
  if (FsHelpers::hasReflowableBookExtension(book.path)) {
    auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (!epub) {
      LOG_ERR("HOME", "OOM: cover EPUB");
      return;
    }
    book.coverBmpPath = epub->getThumbBmpPath();
    const auto thumbPath = epub->getThumbBmpPath(height);
    if (Storage.exists(thumbPath.c_str())) return;

    const bool isTextBook = Txt::isTxtOrMd(book.path);
    const auto companionCover = isTextBook ? Txt::findCompanionCoverImage(book.path) : std::string();
    if (isTextBook && companionCover.empty()) {
      book.coverBmpPath.clear();
      return;
    }

    showLoadingOnce();
    if (isTextBook) {
      epub->setupCacheDir();
      if (Txt::convertCoverImageToBmp(companionCover, thumbPath, height)) return;
    } else if (epub->generateThumbBmpFromSource(height)) {
      return;
    }
  } else if (FsHelpers::hasXtcExtension(book.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: cover XTC");
      return;
    }
    book.coverBmpPath = xtc->getThumbBmpPath();
    if (Storage.exists(xtc->getThumbBmpPath(height).c_str())) return;
    if (xtc->load()) {
      showLoadingOnce();
      if (xtc->generateThumbBmp(height)) return;
    }
  }
  book.coverBmpPath.clear();
}

void HomeActivity::loadRecentCovers(int coverHeight) {
  recentsLoading = true;
  bool showingLoading = false;
  Rect popupRect;

  int progress = 0;
  for (int i = 0; i < static_cast<int>(recentBooks.size()); ++i) {
    RecentBook& book = recentBooks[i];
    // The cover grid shares one slot size; generating at any other height
    // would rescale the dithered thumb at draw time and alias badly. The theme
    // answers per slot because the flat home's hero is drawn larger than its
    // thumbnails; a theme with one slot size returns the same height for all.
    const int slotHeight = UITheme::getInstance().getTheme().homeCoverThumbHeight(renderer, i);
    const int thumbHeight = coverGridUi ? coverGridUi->thumbHeightFor() : (slotHeight > 0 ? slotHeight : coverHeight);
    if (coverGridUi) {
      loadGridCover(book, thumbHeight, showingLoading, popupRect);
      ++progress;
      if (showingLoading) GUI.fillPopupProgress(renderer, popupRect, progress * 100 / recentBooks.size());
      continue;
    }
    if (!book.coverBmpPath.empty()) {
      std::string coverPath = UITheme::getCoverThumbPath(book.coverBmpPath, thumbHeight);
      if (!Storage.exists(coverPath.c_str())) {
        // If epub/txt/md, try to load the metadata for title/author and cover
        if (FsHelpers::hasReflowableBookExtension(book.path)) {
          Epub epub(book.path, "/.crosspoint");
          // Skip loading css since we only need metadata here
          const bool cacheLoaded = epub.load(false, true);

          // Try to generate thumbnail image for Continue Reading card
          if (!showingLoading) {
            showingLoading = true;
            popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
          }
          GUI.fillPopupProgress(renderer, popupRect, 10 + progress * (90 / recentBooks.size()));
          // Without a book cache (e.g. after "Delete Book Cache") there is no cached metadata,
          // so read the cover location straight from the EPUB.
          bool success =
              cacheLoaded ? epub.generateThumbBmp(thumbHeight) : epub.generateThumbBmpFromSource(thumbHeight);
          if (!success) {
            RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
            book.coverBmpPath = "";
          }
          coverRendered = false;
          requestUpdate();
        } else if (FsHelpers::hasXtcExtension(book.path)) {
          // Handle XTC file
          Xtc xtc(book.path, "/.crosspoint");
          if (xtc.load()) {
            // Try to generate thumbnail image for Continue Reading card
            if (!showingLoading) {
              showingLoading = true;
              popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
            }
            GUI.fillPopupProgress(renderer, popupRect, 10 + progress * (90 / recentBooks.size()));
            bool success = xtc.generateThumbBmp(thumbHeight);
            if (!success) {
              RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
              book.coverBmpPath = "";
            }
            coverRendered = false;
            requestUpdate();
          }
        }
      }
    }
    progress++;
  }

  recentsLoaded = true;
  recentsLoading = false;
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  // Plugin System is the global opt-in. Once enabled, expose the Plugins entry
  // even when no SD plugins are installed yet so Plugin Hub can be installed
  // from inside the Plugins screen (or users can sideload plugins manually).
  hasPlugins = SETTINGS.pluginsEnabled != 0;

  const auto& metrics = UITheme::getInstance().getMetrics();
  if (UITheme::getInstance().hasCoverGridHome()) {
    // Screen-lifetime interaction tables and component properties exceed the stack budget.
    coverGridUi = makeUniqueNoThrow<CoverGridHomeUi>(renderer);
    if (!coverGridUi) LOG_ERR("HOME", "OOM: cover grid UI; using standard home");
  }
  loadRecentBooks(coverGridUi ? CoverGridHomeUi::MAX_BOOKS : metrics.homeRecentBooksCount);
  hasContinueReading = !recentBooks.empty();
  if (coverGridUi) {
    fillCoverGridFromLibrary();
    resolveGridCoverPaths();
    const HomeMenuItem slot = slotItem();
    coverGridUi->begin(recentBooks,
                       slot == HomeMenuItem::PLUGINS        ? CoverGridHomeUi::SlotTab::PLUGINS
                       : slot == HomeMenuItem::OPDS_BROWSER ? CoverGridHomeUi::SlotTab::OPDS
                                                            : CoverGridHomeUi::SlotTab::NONE,
                       hasContinueReading);
  } else if (hasContinueReading &&
             (SETTINGS.uiTheme == CrossPointSettings::LYRA || SETTINGS.uiTheme == CrossPointSettings::COVER_GRID)) {
    continueReadingProgress = loadBookProgress(recentBooks.front().path);
  }

  // The carousel's selector rows are the flow, the row of further recents and
  // the menu, so its menu base is the flow plus that row, not the recents count.
  const auto base = isCarouselHome() ? carouselRowBase(2) : static_cast<int>(recentBooks.size());
  selectorIndex = initialMenuItem == HomeMenuItem::NONE ? 0 : base + menuItemToIndex(initialMenuItem, slotItem());

  // The flat home groups the recents into a hero plus a thumbnail row; the
  // classic home reads recentBooks directly.
  if (!coverGridUi && isFlatHome()) {
    buildFlatTiles();
  } else if (!coverGridUi && isCarouselHome()) {
    // The carousel paints every recent at once (the flow's covers plus the row
    // below), so its bars need the same load the flat home's tiles get. Loading
    // here, once on entry, keeps the per-draw path free of the parse: the cache
    // is a no-op after the first call for a path.
    for (const RecentBook& book : recentBooks) {
      HomeProgressCache::getInstance().loadProgressFor(book.path);
    }
  }

  // Trigger first update
  requestUpdate();
}

void HomeActivity::onExit() {
  Activity::onExit();

  coverGridUi.reset();

  // Free the stored cover buffer if any
  freeCoverBuffer();
}

bool HomeActivity::storeCoverBuffer() {
  // render() must have already set the cover rect; without it we'd be back to
  // cloning the whole framebuffer.
  if (coverRectW <= 0 || coverRectH <= 0) return false;
  freeCoverBuffer();
  const size_t needed = renderer.getRegionByteSize(coverRectX, coverRectY, coverRectW, coverRectH);
  if (needed == 0) return false;
  coverBuffer = static_cast<uint8_t*>(malloc(needed));
  if (!coverBuffer) {
    LOG_ERR("HOME", "OOM: cover buffer (%u bytes)", (unsigned)needed);
    return false;
  }
  coverBufferSize = needed;
  coverBufferInverted = display.isInverted();
  if (!renderer.copyRegionToBuffer(coverRectX, coverRectY, coverRectW, coverRectH, coverBuffer, coverBufferSize)) {
    free(coverBuffer);
    coverBuffer = nullptr;
    coverBufferSize = 0;
    return false;
  }
  return true;
}

bool HomeActivity::restoreCoverBuffer() {
  if (!coverBuffer || coverRectW <= 0 || coverRectH <= 0) return false;
  return renderer.copyBufferToRegion(coverRectX, coverRectY, coverRectW, coverRectH, coverBuffer, coverBufferSize);
}

void HomeActivity::freeCoverBuffer() {
  if (coverBuffer) {
    free(coverBuffer);
    coverBuffer = nullptr;
  }
  coverBufferSize = 0;
  coverBufferStored = false;
}

void HomeActivity::loop() {
  const int menuCount = getMenuItemCount();
  const auto& metrics = UITheme::getInstance().getMetrics();

  auto activateSelection = [this] {
    if (selectorIndex < recentBooks.size()) {
      onRecentBookSelected(recentBooks[selectorIndex].path);
      return;
    }
    activateMenuItem(selectorIndex - static_cast<int>(recentBooks.size()));
  };

  if (isFlatHome()) {
    loopFlat();
    return;
  }
  if (isCarouselHome()) {
    loopCarousel();
    return;
  }

  // Cover grid home splits navigation by button group (see below); the flat
  // next/previous cycle is for the classic list home only.
  if (!coverGridUi) {
    buttonNavigator.onNext([this, menuCount] {
      selectorIndex = ButtonNavigator::nextIndex(selectorIndex, menuCount);
      requestUpdate();
    });

    buttonNavigator.onPrevious([this, menuCount] {
      selectorIndex = ButtonNavigator::previousIndex(selectorIndex, menuCount);
      requestUpdate();
    });
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }

  // Back is otherwise unused on the home menu: open the most recently read
  // book directly (recentBooks is most-recent-first and already pruned of
  // files missing from the SD card).
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && hasContinueReading && !recentBooks.empty()) {
    onRecentBookSelected(recentBooks[0].path);
    return;
  }

  if (coverGridUi) {
    const int touched = coverGridUi->selectedAction(mappedInput);
    if (touched >= 0 && touched < menuCount) {
      selectorIndex = touched;
      activateSelection();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateSelection();
      return;
    }
    // Side page buttons walk the covers, front Left/Right walk the tabs
    // (selectorIndex is flat: books first, then the tab items). A press while
    // selection sits in the other band jumps into this band first.
    const int bookCount = static_cast<int>(recentBooks.size());
    const auto cycleBand = [this](const int base, const int count, const int dir) {
      if (count <= 0) return;
      int idx = selectorIndex - base;
      if (idx < 0 || idx >= count) {
        idx = dir > 0 ? 0 : count - 1;
      } else {
        idx = (idx + count + dir) % count;
      }
      selectorIndex = base + idx;
      requestUpdate();
    };
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, -1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, +1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [this, &cycleBand] {
      const int bookCount = static_cast<int>(recentBooks.size());
      cycleBand(bookCount, getMenuItemCount() - bookCount, -1);
    });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [this, &cycleBand] {
      const int bookCount = static_cast<int>(recentBooks.size());
      cycleBand(bookCount, getMenuItemCount() - bookCount, +1);
    });
    return;
  }

  // Match the rendered cover grid, which lays tiles inside getContentArea()
  // (origin content.x + contentSidePadding, span content.width). Using
  // screen-relative getScreenWidth()/contentSidePadding here offset the touch
  // targets from the drawn covers by content.x on bezel-inset panels (EEGO A4).
  const Rect content = UITheme::getInstance().getContentArea(renderer);
  const int coverColumnCount = std::max(1, metrics.homeRecentBooksCount);
  const int recentCount = std::min(static_cast<int>(recentBooks.size()), coverColumnCount);
  const int coverColumnWidth = (content.width - 2 * metrics.contentSidePadding) / coverColumnCount;
  int touchedBook = -1;
  const auto coverTouch = mappedInput.colTouch(touchedBook, content.x + metrics.contentSidePadding, coverColumnWidth,
                                               recentCount, metrics.homeTopPadding,
                                               metrics.homeTopPadding + metrics.homeCoverTileHeight, coverColumnWidth);
  if (coverTouch != MappedInputManager::RowTouch::None) {
    if (coverTouch == MappedInputManager::RowTouch::Down) {
      if (selectorIndex != touchedBook) {
        selectorIndex = touchedBook;
        requestUpdate();
      }
    } else {
      selectorIndex = touchedBook;
      haptic_feedback::touchAction();
      activateSelection();
    }
    return;
  }

  const int menuTop = metrics.homeTopPadding + metrics.homeCoverTileHeight + metrics.homeMenuTopOffset;
  const int renderedMenuCount =
      menuCount - (metrics.homeContinueReadingInMenu ? 0 : static_cast<int>(recentBooks.size()));
  int menuRow = -1;
  // Row height from the theme, not the metrics table: RoundedRaff draws
  // font-derived rows and the touch grid must match the visuals exactly.
  const int menuRowHeight = GUI.getMenuRowHeight(renderer);
  const auto menuTouch = mappedInput.rowTouch(menuRow, menuTop, menuRowHeight + metrics.menuSpacing, renderedMenuCount,
                                              0, INT32_MAX, menuRowHeight);
  if (menuTouch != MappedInputManager::RowTouch::None) {
    const int touchedIndex =
        metrics.homeContinueReadingInMenu ? menuRow : menuRow + static_cast<int>(recentBooks.size());
    if (menuTouch == MappedInputManager::RowTouch::Down) {
      if (selectorIndex != touchedIndex) {
        selectorIndex = touchedIndex;
        requestUpdate();
      }
    } else {
      selectorIndex = touchedIndex;
      haptic_feedback::touchAction();
      activateSelection();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateSelection();
  }
}

void HomeActivity::render(RenderLock&&) {
  if (isFlatHome()) {
    renderFlat();
    return;
  }
  if (isCarouselHome()) {
    renderCarousel();
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();
  // Content columns clear the bezel insets on rounded panels. The header
  // self-insets in drawHeader, so only the cover/menu need it here.
  const Rect content = UITheme::getInstance().getContentArea(renderer);

  renderer.clearScreen();
  if (coverGridUi) {
    const auto drawGrid = [&] {
      renderer.clearScreen();
      coverGridUi->setSelection(selectorIndex);
      UITheme::getInstance().drawCoverGridHome(*coverGridUi);
      // Front Left/Right walk the tabs, so their hints read Left/Right; the
      // side page buttons (unhinted) walk the covers.
      const auto labels = mappedInput.mapLabels(hasContinueReading ? tr(STR_RESUME) : "", tr(STR_SELECT),
                                                tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    };
    drawGrid();
    // Slot heights are recorded during the draw above; a change (first layout
    // pass, orientation switch) means the paths must point at those sizes and
    // any missing thumbs must be generated. Resolve the covers before the
    // panel is touched and redraw into the framebuffer, so Home paints once
    // instead of three e-ink refreshes (placeholder, placeholder, covers).
    if (coverGridUi->takeThumbHeightChanged()) {
      coverGridUi->refreshCoverPaths();
      recentsLoaded = false;
    }
    if (!recentsLoaded && !recentsLoading) {
      loadRecentCovers(CoverGridHomeUi::THUMB_HEIGHT);
      coverGridUi->refreshCoverPaths();
      drawGrid();
      if (coverGridUi->takeThumbHeightChanged()) {
        coverGridUi->refreshCoverPaths();
        recentsLoaded = false;
        requestUpdate();
      }
    }
    renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                   : HalDisplay::FAST_REFRESH);
    firstRenderDone = true;
    return;
  }
  // A cover snapshot from the other output polarity holds the other byte form (night mode keeps images pre-inverted so
  // they stay positive): pasting it back after a theme switch showed the cover as a negative. Redraw it instead.
  if (coverBufferStored && coverBufferInverted != display.isInverted()) {
    freeCoverBuffer();
    coverRendered = false;
  }
  bool bufferRestored = coverRendered && coverBufferStored && restoreCoverBuffer();

  // Band spans topPadding..homeTopPadding: the cover tile starts at the fixed
  // homeTopPadding, so the height must shrink by topPadding or the band (and a
  // centered title, e.g. RoundedRaff's book title) sinks into the tile.
  // Home is the stack root: no back button in its header.
  const Rect headerBand{0, metrics.topPadding, pageWidth, metrics.homeTopPadding - metrics.topPadding};
  GUI.drawHeader(renderer, headerBand,
                 metrics.homeContinueReadingInMenu && !recentBooks.empty() ? recentBooks[0].title.c_str() : nullptr,
                 nullptr, false);
  GUI.drawHomeBrand(renderer, headerBand);

  // Record the tile rect so storeCoverBuffer (called from the theme) knows
  // which sub-region of the framebuffer to snapshot. ~16 KB in Portrait
  // instead of the 48 KB full framebuffer the previous bind captured.
  coverRectX = content.x;
  coverRectY = metrics.homeTopPadding;
  coverRectW = content.width;
  coverRectH = metrics.homeCoverTileHeight;

  GUI.drawRecentBookCover(renderer, Rect{content.x, metrics.homeTopPadding, content.width, metrics.homeCoverTileHeight},
                          recentBooks, selectorIndex, coverRendered, coverBufferStored, bufferRestored,
                          std::bind(&HomeActivity::storeCoverBuffer, this), continueReadingProgress);

  // Build menu items dynamically
  char const* menuLabels[kMaxHomeMenuItems];
  UIIcon menuIcons[kMaxHomeMenuItems];
  const int menuCount = homeMenuItems(menuLabels, menuIcons);

  GUI.drawButtonMenu(
      renderer,
      Rect{content.x, metrics.homeTopPadding + metrics.homeCoverTileHeight + metrics.homeMenuTopOffset, content.width,
           pageHeight - (metrics.headerHeight + metrics.homeTopPadding + metrics.verticalSpacing +
                         metrics.homeMenuTopOffset + metrics.buttonHintsHeight)},
      menuCount, metrics.homeContinueReadingInMenu ? selectorIndex : selectorIndex - recentBooks.size(),
      [&menuLabels](int index) { return std::string(menuLabels[index]); },
      [&menuIcons](int index) { return menuIcons[index]; });

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);

  firstRenderDone = true;
  if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    const int themeThumbHeight = GUI.homeCoverThumbHeight(renderer);
    loadRecentCovers(themeThumbHeight > 0 ? themeThumbHeight : metrics.homeCoverHeight);
  }
}

// --- Flat home ------------------------------------------------------------------
// See BaseTheme::HomeLayout: the hero card, the thumbnail row and the menu band
// are the theme's; the tiles, their series metadata and the navigation are here.

bool HomeActivity::readSeriesMetadata(const std::string& path, std::string& seriesName, std::string& seriesIndex) {
  seriesName.clear();
  seriesIndex.clear();
  if (!FsHelpers::hasReflowableBookExtension(path)) return false;
  // Heap-allocated, like the cover loaders here: an Epub object is larger than
  // the task stack budget.
  auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
  if (!epub) return false;
  // buildIfMissing=false: entering home must not trigger a slow re-parse. A book
  // whose metadata cache is missing simply renders without its series.
  if (!epub->load(false, true)) return false;
  Epub::SyncMetadata metadata;
  if (!epub->loadSyncMetadata(metadata) || metadata.series.empty()) return false;
  seriesName = std::move(metadata.series);
  if (metadata.seriesIndex.has_value()) {
    // %g so a whole ordinal prints as "2", not "2.0".
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%g", static_cast<double>(*metadata.seriesIndex));
    seriesIndex = buffer;
  }
  return true;
}

void HomeActivity::buildFlatTiles() {
  flatTiles.clear();
  if (recentBooks.empty()) return;

  // One metadata read per recent, reused for the hero's series line and for
  // grouping the row. AaluFlatMetrics caps the recents at the hero plus the
  // row's three tiles, so the row can never overflow its columns.
  std::vector<std::string> seriesNames(recentBooks.size());
  std::vector<std::string> seriesIndexes(recentBooks.size());
  for (size_t i = 0; i < recentBooks.size(); ++i) {
    readSeriesMetadata(recentBooks[i].path, seriesNames[i], seriesIndexes[i]);
  }
  SeriesGrouping::loadSeriesCounts();

  // The hero is always a single book: it is the continue-reading anchor, and
  // stack visuals would dilute it.
  FlatHomeTile hero;
  hero.members.push_back(&recentBooks.front());
  hero.seriesName = seriesNames.front();
  hero.seriesIndex = seriesIndexes.front();
  flatTiles.push_back(std::move(hero));

  // The row groups by series -- the shelf's own rule -- so one series takes one
  // tile instead of one slot per member. Tile order follows recents order.
  for (size_t i = 1; i < recentBooks.size(); ++i) {
    int match = -1;
    for (size_t t = 1; t < flatTiles.size(); ++t) {
      const FlatHomeTile& tile = flatTiles[t];
      if (SeriesGrouping::shouldGroup(tile.members.front()->path, tile.seriesName, recentBooks[i].path,
                                      seriesNames[i])) {
        match = static_cast<int>(t);
        break;
      }
    }
    if (match < 0) {
      FlatHomeTile tile;
      tile.members.push_back(&recentBooks[i]);
      tile.seriesName = seriesNames[i];
      tile.seriesIndex = seriesIndexes[i];
      flatTiles.push_back(std::move(tile));
    } else {
      flatTiles[match].members.push_back(&recentBooks[i]);
    }
  }

  // Stack size: the recents that landed in the tile, raised to the real total
  // once a drill-in has walked the series on the SD card.
  for (size_t t = 1; t < flatTiles.size(); ++t) {
    FlatHomeTile& tile = flatTiles[t];
    tile.stackSize = static_cast<int>(tile.members.size());
    if (tile.seriesName.empty()) continue;
    const int cached =
        SeriesGrouping::lookupSeriesCount(SeriesGrouping::countCacheKey(tile.members.front()->path, tile.seriesName));
    if (cached > tile.stackSize) tile.stackSize = cached;
  }

  for (const FlatHomeTile& tile : flatTiles) {
    if (!tile.members.empty()) HomeProgressCache::getInstance().loadProgressFor(tile.members.front()->path);
  }
}

void HomeActivity::activateFlatTile(const int tileIndex) {
  if (tileIndex < 0 || tileIndex >= static_cast<int>(flatTiles.size())) return;
  const FlatHomeTile& tile = flatTiles[tileIndex];
  if (tile.members.empty()) return;
  if (tile.stackSize <= 1) {
    onRecentBookSelected(tile.members.front()->path);
    return;
  }

  // Series stack: the F2 drill-in viewer. The cached member list is keyed the
  // same way the shelf and the viewer key it, so a series already opened from
  // the shelf opens instantly; otherwise the SD card is walked once and the
  // result persisted.
  const std::string cacheKey = SeriesGrouping::countCacheKey(tile.members.front()->path, tile.seriesName);
  std::vector<SeriesGrouping::SeriesBook> books;
  if (!SeriesGrouping::loadCachedBooks(cacheKey, books)) {
    std::vector<SeriesGrouping::SeriesBook> seed;
    seed.reserve(tile.members.size());
    for (const RecentBook* book : tile.members) {
      seed.push_back(SeriesGrouping::SeriesBook{book->path, book->title, tile.seriesName, std::nullopt});
    }
    const Rect popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    GUI.fillPopupProgress(renderer, popupRect, 0);
    books = SeriesGrouping::discoverSeriesMembers(std::move(seed), renderer, popupRect,
                                                  HomeRenderer::kThumbnailCoverHeight);
    SeriesGrouping::saveCachedBooks(cacheKey, books);
  }

  std::string title = tile.seriesName;
  if (title.empty()) {
    // Folder-grouped stack: the parent folder names the series.
    const std::string& path = tile.members.front()->path;
    const auto lastSlash = path.find_last_of('/');
    if (lastSlash != std::string::npos && lastSlash > 0) {
      const auto prevSlash = path.find_last_of('/', lastSlash - 1);
      const auto start = prevSlash == std::string::npos ? 0 : prevSlash + 1;
      title = path.substr(start, lastSlash - start);
    }
  }

  activityManager.pushActivity(
      std::make_unique<SeriesViewerActivity>(renderer, mappedInput, std::move(title), std::move(books)));
}

int HomeActivity::flatFocusRow(const int selector) const {
  if (selector <= 0) return 0;
  return selector <= flatThumbCount() ? 1 : 2;
}

int HomeActivity::flatRowBase(const int row) const {
  if (row <= 0) return 0;
  if (row == 1) return 1;
  return 1 + flatThumbCount();
}

int HomeActivity::flatRowItemCount(const int row) const {
  if (row == 0) return flatTiles.empty() ? 0 : 1;
  if (row == 1) return flatThumbCount();
  char const* labels[kMaxHomeMenuItems];
  UIIcon icons[kMaxHomeMenuItems];
  return homeMenuItems(labels, icons);
}

void HomeActivity::moveFlatFocus(const int dRow, const int dCol) {
  constexpr int kRows = 3;  // hero, thumbnail row, menu band
  if (dRow != 0) {
    int row = flatFocusRow(selectorIndex);
    for (int step = 0; step < kRows; ++step) {
      row = (row + dRow + kRows) % kRows;
      if (flatRowItemCount(row) > 0) {
        // There is one thumbnail row, so a vertical move has no column to
        // preserve: it lands on the row's first tile.
        selectorIndex = flatRowBase(row);
        requestUpdate();
        return;
      }
    }
    return;
  }
  if (dCol == 0) return;
  const int row = flatFocusRow(selectorIndex);
  const int count = flatRowItemCount(row);
  if (count <= 1) return;
  const int base = flatRowBase(row);
  selectorIndex = base + ((selectorIndex - base + count + dCol) % count);
  requestUpdate();
}

void HomeActivity::activateFlatSelection() {
  // Release the cover snapshot before leaving home: the sub-activities are
  // heap-hungry (the transfer server especially) and the band is repainted on
  // the way back anyway.
  freeCoverBuffer();
  const int row = flatFocusRow(selectorIndex);
  if (row == 0) {
    activateFlatTile(0);
    return;
  }
  if (row == 1) {
    activateFlatTile(selectorIndex);
    return;
  }
  activateMenuItem(selectorIndex - flatRowBase(2));
}

int HomeActivity::horizontalSwipeStep() const {
  const auto swipe = mappedInput.wasSwipe();
  if (swipe != MappedInputManager::SwipeDir::Left && swipe != MappedInputManager::SwipeDir::Right) return 0;
  // The left edge belongs to Back: every activity folds that same swipe into
  // wasReleased(Button::Back), and on an empty home the Back check above falls
  // through to here.
  if (mappedInput.wasBackGesture()) return 0;
  // wasSwipe reports a direction, not the travel the step is a sign of.
  return AaluHomeLayout::rowSwipeStep(swipe == MappedInputManager::SwipeDir::Left ? -1 : +1);
}

void HomeActivity::loopFlat() {
  // Back keeps the classic home's shortcut: open the most recently read book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && !recentBooks.empty()) {
    onRecentBookSelected(recentBooks.front().path);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateFlatSelection();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    moveFlatFocus(-1, 0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moveFlatFocus(+1, 0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    moveFlatFocus(0, -1);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    moveFlatFocus(0, +1);
    return;
  }

  // Touch: a swipe is the row's arrow keys on a touch board -- the bands below
  // are hit-tested by tap, and a swipe is neither a Down nor a Tap (its travel
  // cancels the SDK's tap candidate), so without this the flat home has no way
  // to move the selection sideways.
  if (const int step = horizontalSwipeStep(); step != 0) {
    moveFlatFocus(0, step);
    return;
  }

  // Touch: hero, then the thumbnail row, then the menu band. Every band comes
  // from the theme's geometry, so a tap lands on the tile that was painted.
  const Rect content = UITheme::getInstance().getContentArea(renderer);
  int column = -1;
  const auto applyTouch = [this](const int selector, const MappedInputManager::RowTouch touch) {
    if (touch == MappedInputManager::RowTouch::Tap) {
      selectorIndex = selector;
      haptic_feedback::touchAction();
      activateFlatSelection();
    } else if (touch == MappedInputManager::RowTouch::Down && selectorIndex != selector) {
      selectorIndex = selector;
      requestUpdate();
    }
  };

  const Rect hero = GUI.flatHomeHeroRect(content, renderer);
  const auto heroTouch =
      mappedInput.colTouch(column, hero.x, std::max(1, hero.width), 1, hero.y, hero.y + hero.height, hero.width);
  if (heroTouch != MappedInputManager::RowTouch::None) {
    applyTouch(0, heroTouch);
    return;
  }

  const int thumbs = flatThumbCount();
  if (thumbs > 0) {
    const Rect first = GUI.flatHomeThumbRect(content, 0, thumbs, renderer);
    const int step = thumbs > 1 ? GUI.flatHomeThumbRect(content, 1, thumbs, renderer).x - first.x : first.width;
    const auto touch =
        mappedInput.colTouch(column, first.x, std::max(1, step), thumbs, first.y, first.y + first.height, first.width);
    if (touch != MappedInputManager::RowTouch::None) {
      applyTouch(1 + column, touch);
      return;
    }
  }

  char const* labels[kMaxHomeMenuItems];
  UIIcon icons[kMaxHomeMenuItems];
  const int menuCount = homeMenuItems(labels, icons);
  const Rect band = GUI.homeMenuBand(content);
  const Rect firstTile = GUI.homeMenuTileRect(band, 0, menuCount);
  const int tileStep = menuCount > 1 ? GUI.homeMenuTileRect(band, 1, menuCount).x - firstTile.x : firstTile.width;
  const auto menuTouch = mappedInput.colTouch(column, firstTile.x, std::max(1, tileStep), menuCount, firstTile.y,
                                              firstTile.y + firstTile.height, firstTile.width);
  if (menuTouch != MappedInputManager::RowTouch::None) {
    applyTouch(1 + thumbs + column, menuTouch);
  }
}

void HomeActivity::renderFlat() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const Rect content = UITheme::getInstance().getContentArea(renderer);

  renderer.clearScreen();

  // A snapshot from the other output polarity holds the other byte form (night
  // mode keeps images pre-inverted): redraw it instead of pasting it back.
  if (coverBufferStored && coverBufferInverted != display.isInverted()) {
    freeCoverBuffer();
    coverRendered = false;
  }
  bool bufferRestored = coverRendered && coverBufferStored && restoreCoverBuffer();

  const Rect headerBand{0, metrics.topPadding, pageWidth, metrics.homeTopPadding - metrics.topPadding};
  GUI.drawHeader(renderer, headerBand, nullptr, nullptr, false);
  GUI.drawHomeBrand(renderer, headerBand);

  // Record the band before the theme paints into it: storeCoverBuffer()
  // snapshots exactly this region.
  const Rect coverBand = GUI.flatHomeCoverBand(content, renderer);
  coverRectX = coverBand.x;
  coverRectY = coverBand.y;
  coverRectW = coverBand.width;
  coverRectH = coverBand.height;
  GUI.drawFlatHomeCover(renderer, content, flatTiles, selectorIndex, coverRendered, coverBufferStored, bufferRestored,
                        std::bind(&HomeActivity::storeCoverBuffer, this));

  char const* menuLabels[kMaxHomeMenuItems];
  UIIcon menuIcons[kMaxHomeMenuItems];
  const int menuCount = homeMenuItems(menuLabels, menuIcons);
  GUI.drawButtonMenu(
      renderer, GUI.homeMenuBand(content), menuCount, selectorIndex - flatRowBase(2),
      [&menuLabels](int index) { return std::string(menuLabels[index]); },
      [&menuIcons](int index) { return menuIcons[index]; });

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;

  if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    const int themeThumbHeight = GUI.homeCoverThumbHeight(renderer);
    loadRecentCovers(themeThumbHeight > 0 ? themeThumbHeight : metrics.homeCoverHeight);
  }
}

// --- Carousel home ---------------------------------------------------------------
// See BaseTheme::HomeLayout: the flow, its title and the menu band are the
// theme's; the recents and the navigation are here. The boots are the raw
// recents -- no series grouping -- so the flow is a flow of books, not stacks.

int HomeActivity::carouselCoverCount() const {
  const int count = static_cast<int>(recentBooks.size());
  return count < AaluCarouselLayout::kVisibleCovers ? count : AaluCarouselLayout::kVisibleCovers;
}

int HomeActivity::carouselRowRecents() const {
  const int extra = static_cast<int>(recentBooks.size()) - AaluCarouselLayout::kVisibleCovers;
  if (extra <= 0) return 0;
  // The theme owns the row's geometry, so the row is walked only when the
  // painter draws one and a tap maps to the tile that was painted.
  const Rect content = UITheme::getInstance().getContentArea(renderer);
  const Rect first = GUI.carouselHomeRowRect(content, 0, static_cast<int>(recentBooks.size()), renderer);
  if (first.width <= 0 || first.height <= 0) return 0;
  return extra < AaluCarouselLayout::kRowSlots ? extra : AaluCarouselLayout::kRowSlots;
}

int HomeActivity::carouselFocusRow(const int selector) const {
  if (selector < carouselCoverCount()) return 0;
  return selector < carouselRowBase(2) ? 1 : 2;
}

int HomeActivity::carouselRowBase(const int row) const {
  if (row <= 0) return 0;
  if (row == 1) return carouselCoverCount();
  return carouselCoverCount() + carouselRowRecents();
}

int HomeActivity::carouselRowItemCount(const int row) const {
  if (row == 0) return carouselCoverCount();
  if (row == 1) return carouselRowRecents();
  char const* labels[kMaxHomeMenuItems];
  UIIcon icons[kMaxHomeMenuItems];
  return homeMenuItems(labels, icons);
}

void HomeActivity::moveCarouselFocus(const int dRow, const int dCol) {
  constexpr int kRows = 3;  // cover flow, recent row, menu band
  if (dRow != 0) {
    int row = carouselFocusRow(selectorIndex);
    for (int step = 0; step < kRows; ++step) {
      row = (row + dRow + kRows) % kRows;
      if (carouselRowItemCount(row) > 0) {
        selectorIndex = carouselRowBase(row);
        // The flow's centre cover moves with the row, so the band snapshot is
        // stale the moment the selection does.
        coverBufferStored = false;
        requestUpdate();
        return;
      }
    }
    return;
  }
  if (dCol == 0) return;
  const int row = carouselFocusRow(selectorIndex);
  const int count = carouselRowItemCount(row);
  if (count <= 1) return;
  const int base = carouselRowBase(row);
  // Wraps at both ends: the cover flow wraps, and so does the menu band.
  selectorIndex = base + ((selectorIndex - base + count + dCol) % count);
  if (row == 0) {
    carouselCenter = selectorIndex;
    coverBufferStored = false;
  }
  requestUpdate();
}

void HomeActivity::activateCarouselSelection() {
  // Release the cover snapshot before leaving home: the sub-activities are
  // heap-hungry, and the band is repainted on the way back anyway.
  freeCoverBuffer();
  const int row = carouselFocusRow(selectorIndex);
  if (row == 0) {
    if (selectorIndex < static_cast<int>(recentBooks.size())) onRecentBookSelected(recentBooks[selectorIndex].path);
    return;
  }
  if (row == 1) {
    const int index = AaluCarouselLayout::kVisibleCovers + selectorIndex - carouselRowBase(1);
    if (index < static_cast<int>(recentBooks.size())) onRecentBookSelected(recentBooks[index].path);
    return;
  }
  activateMenuItem(selectorIndex - carouselRowBase(2));
}

void HomeActivity::loopCarousel() {
  // Back keeps the classic home's shortcut: open the most recently read book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && !recentBooks.empty()) {
    onRecentBookSelected(recentBooks.front().path);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateCarouselSelection();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    moveCarouselFocus(-1, 0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moveCarouselFocus(+1, 0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    moveCarouselFocus(0, -1);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    moveCarouselFocus(0, +1);
    return;
  }

  // Touch: a swipe is the flow's arrow keys on a touch board -- the slots below
  // are hit-tested by tap, and a swipe is neither a Down nor a Tap (its travel
  // cancels the SDK's tap candidate), so without this the carousel can only be
  // moved by tapping a slot, never by swiping the flow.
  if (const int step = horizontalSwipeStep(); step != 0) {
    moveCarouselFocus(0, step);
    return;
  }

  // Touch: the flow's slots, then the menu band. Every band comes from the
  // theme's geometry, so a tap lands on the cover or tile that was painted. The
  // slots overlap, so the centre cover is tested first and the far slots last --
  // the same order the painter stacks them in.
  const Rect content = UITheme::getInstance().getContentArea(renderer);
  const int count = carouselCoverCount();
  int column = -1;
  const auto applyTouch = [this](const int selector, const bool isCover, const MappedInputManager::RowTouch touch) {
    if (touch == MappedInputManager::RowTouch::Tap) {
      selectorIndex = selector;
      if (isCover) carouselCenter = selector;
      haptic_feedback::touchAction();
      activateCarouselSelection();
    } else if (touch == MappedInputManager::RowTouch::Down && selectorIndex != selector) {
      selectorIndex = selector;
      if (isCover) carouselCenter = selector;
      coverBufferStored = false;
      requestUpdate();
    }
  };

  static constexpr int kSlotOrder[5] = {0, -1, 1, -2, 2};
  for (const int offset : kSlotOrder) {
    if (offset != 0 && (offset >= count || -offset >= count)) continue;
    const Rect slot = GUI.carouselHomeSlotRect(content, offset, renderer);
    if (slot.width <= 0 || slot.height <= 0) continue;
    const int index = ((carouselCenter + offset) % count + count) % count;
    const auto touch =
        mappedInput.colTouch(column, slot.x, std::max(1, slot.width), 1, slot.y, slot.y + slot.height, slot.width);
    if (touch != MappedInputManager::RowTouch::None) {
      applyTouch(index, true, touch);
      return;
    }
  }

  const int rowCount = carouselRowRecents();
  if (rowCount > 0) {
    const Rect first = GUI.carouselHomeRowRect(content, 0, static_cast<int>(recentBooks.size()), renderer);
    const int step =
        rowCount > 1 ? GUI.carouselHomeRowRect(content, 1, static_cast<int>(recentBooks.size()), renderer).x - first.x
                     : first.width;
    const auto touch = mappedInput.colTouch(column, first.x, std::max(1, step), rowCount, first.y,
                                            first.y + first.height, first.width);
    if (touch != MappedInputManager::RowTouch::None) {
      applyTouch(carouselRowBase(1) + column, false, touch);
      return;
    }
  }

  char const* labels[kMaxHomeMenuItems];
  UIIcon icons[kMaxHomeMenuItems];
  const int menuCount = homeMenuItems(labels, icons);
  const Rect band = GUI.homeMenuBand(content);
  const Rect firstTile = GUI.homeMenuTileRect(band, 0, menuCount);
  const int tileStep = menuCount > 1 ? GUI.homeMenuTileRect(band, 1, menuCount).x - firstTile.x : firstTile.width;
  const auto menuTouch = mappedInput.colTouch(column, firstTile.x, std::max(1, tileStep), menuCount, firstTile.y,
                                              firstTile.y + firstTile.height, firstTile.width);
  if (menuTouch != MappedInputManager::RowTouch::None) {
    applyTouch(carouselRowBase(2) + column, false, menuTouch);
  }
}

void HomeActivity::renderCarousel() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const Rect content = UITheme::getInstance().getContentArea(renderer);

  renderer.clearScreen();

  // A snapshot from the other output polarity holds the other byte form (night
  // mode keeps images pre-inverted): redraw it instead of pasting it back.
  if (coverBufferStored && coverBufferInverted != display.isInverted()) {
    freeCoverBuffer();
    coverRendered = false;
  }
  bool bufferRestored = coverRendered && coverBufferStored && restoreCoverBuffer();

  const Rect headerBand{0, metrics.topPadding, pageWidth, metrics.homeTopPadding - metrics.topPadding};
  GUI.drawHeader(renderer, headerBand, nullptr, nullptr, false);
  GUI.drawHomeBrand(renderer, headerBand);

  // Record the band before the theme paints into it: storeCoverBuffer()
  // snapshots exactly this region. The selected book's description is resolved
  // first, because it is what decides the band's bottom and whether the row is
  // there; the theme keeps it until the selection changes again.
  const int recentCount = static_cast<int>(recentBooks.size());
  GUI.prepareCarouselSelection(recentCount > 0 ? recentBooks[carouselCenter % recentCount].path : std::string());
  const Rect coverBand = GUI.carouselHomeCoverBand(content, recentCount, renderer);
  coverRectX = coverBand.x;
  coverRectY = coverBand.y;
  coverRectW = coverBand.width;
  coverRectH = coverBand.height;
  const int focusRow = carouselFocusRow(selectorIndex);
  const int rowFocused = focusRow == 1 ? selectorIndex - carouselRowBase(1) : -1;
  GUI.drawCarouselHomeCover(renderer, content, recentBooks, carouselCenter, focusRow == 0, rowFocused, coverRendered,
                            coverBufferStored, bufferRestored, std::bind(&HomeActivity::storeCoverBuffer, this));

  char const* menuLabels[kMaxHomeMenuItems];
  UIIcon menuIcons[kMaxHomeMenuItems];
  const int menuCount = homeMenuItems(menuLabels, menuIcons);
  const int menuSelected = focusRow == 2 ? selectorIndex - carouselRowBase(2) : -1;
  GUI.drawButtonMenu(
      renderer, GUI.homeMenuBand(content), menuCount, menuSelected,
      [&menuLabels](int index) { return std::string(menuLabels[index]); },
      [&menuIcons](int index) { return menuIcons[index]; });

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;

  if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    const int themeThumbHeight = GUI.homeCoverThumbHeight(renderer);
    loadRecentCovers(themeThumbHeight > 0 ? themeThumbHeight : metrics.homeCoverHeight);
  }
}

void HomeActivity::onRecentBookSelected(const std::string& path) { activityManager.goToReader(path); }

void HomeActivity::onFileBrowserOpen() { activityManager.goToFileBrowser(); }

void HomeActivity::onLibraryOpen() { activityManager.goToLibrary(); }

void HomeActivity::onSettingsOpen() { activityManager.goToSettings(); }

void HomeActivity::onFileTransferOpen() { activityManager.goToFileTransfer(); }

void HomeActivity::onOpdsBrowserOpen() { activityManager.goToBrowser(); }

void HomeActivity::onPluginsOpen() { activityManager.goToPlugins(); }
