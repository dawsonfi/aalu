#include "AaluCarouselTheme.h"

#include <Bitmap.h>
#include <Epub.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "AaluCarouselLayout.h"
#include "RecentBooksStore.h"
#include "components/HomeProgressCache.h"
#include "components/HomeRenderer.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/HtmlToPlainText.h"

namespace {

using AaluCarouselLayout::Geometry;

// `recentCount` decides whether the row below the title is present, and
// `hasDescription` whether the selected book's description takes that band
// instead, so every caller that places, paints or hit-tests the band passes
// both.
Geometry geometryFor(const Rect& content, const GfxRenderer& renderer, const int recentCount,
                     const bool hasDescription) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return AaluCarouselLayout::compute(content.width, content.height, metrics.homeTopPadding, metrics.buttonHintsHeight,
                                     renderer.getLineHeight(UI_12_FONT_ID), renderer.getLineHeight(UI_10_FONT_ID),
                                     recentCount, hasDescription);
}

// The book's description with its markup taken off: an EPUB's dc:description is
// XHTML in every book that carries one. Empty when the book has none.
std::string readDescription(const std::string& bookPath) {
  Epub epub(bookPath, "/.crosspoint");
  std::string description;
  if (!epub.loadDescription(description)) return {};
  std::string text = htmlToPlainText(std::move(description), ' ');
  std::replace(text.begin(), text.end(), '\n', ' ');
  return text;
}

// Slot offset (-2..+2) to the side-tile cache index; the centre cover has none.
int cacheIndex(const int offset) {
  if (offset == -2) return 0;
  if (offset == -1) return 1;
  if (offset == 1) return 2;
  return 3;
}

Rect rectOf(const Rect& content, const AaluCarouselLayout::SlotBox& box) {
  return Rect{content.x + box.x, content.y + box.y, box.width, box.height};
}

// One row tile's slot on the shared grid, and the cover centred inside it.
// Both the painter and the focus outline read these, and HomeActivity's touch
// band comes from carouselHomeRowRect(), so they cannot drift apart.
Rect rowSlotRect(const Rect& content, const Geometry& g, const int index) {
  return Rect{content.x + AaluCarouselLayout::rowTileX(content.width, index), content.y + g.rowY,
              AaluHomeLayout::kRowTileWidth, g.rowHeight};
}

Rect rowCoverRect(const Rect& content, const Geometry& g, const int index) {
  const Rect slot = rowSlotRect(content, g, index);
  return Rect{slot.x + (slot.width - g.rowCoverWidth) / 2, slot.y, g.rowCoverWidth, g.rowCoverHeight};
}

int rowTileCount(const Geometry& g, const int recentCount) {
  if (!g.rowVisible) return 0;
  const int extra = recentCount - AaluCarouselLayout::kVisibleCovers;
  return extra < AaluCarouselLayout::kRowSlots ? extra : AaluCarouselLayout::kRowSlots;
}

// The keystone shape's columns interpolate from the left edge's height to the
// right edge's, each centred in the box. `fill` paints the solid shape (a cover
// with no artwork); otherwise only the top and bottom edges and the two side
// edges are drawn, over the blitted cover.
void drawPerspectiveOutline(GfxRenderer& renderer, const Rect& bbox, const int hL, const int hR, const bool fill) {
  const int w = bbox.width;
  if (w <= 0 || hL <= 0 || hR <= 0) return;
  const int hMax = std::max(hL, hR);

  if (fill) {
    for (int dx = 0; dx < w; ++dx) {
      const int colH = (w == 1) ? hL : (hL + (hR - hL) * dx / (w - 1));
      if (colH <= 0) continue;
      const int colTop = (hMax - colH) / 2;
      renderer.fillRect(bbox.x + dx, bbox.y + colTop, 1, colH, true);
    }
    return;
  }

  const int topL = (hMax - hL) / 2;
  const int topR = (hMax - hR) / 2;
  const int botL = topL + hL - 1;
  const int botR = topR + hR - 1;
  const int rightX = bbox.x + w - 1;
  renderer.drawLine(bbox.x, bbox.y + topL, rightX, bbox.y + topR, 2, true);
  renderer.drawLine(bbox.x, bbox.y + botL, rightX, bbox.y + botR, 2, true);
  renderer.fillRect(bbox.x, bbox.y + topL, 2, hL, true);
  renderer.fillRect(rightX - 1, bbox.y + topR, 2, hR, true);
}

void drawPerspectiveCoverInto(GfxRenderer& renderer, const Rect& bbox, const RecentBook& book, const int hL,
                              const int hR, const int targetHeight) {
  const std::string thumbPath =
      book.coverBmpPath.empty() ? std::string() : UITheme::getCoverThumbPath(book.coverBmpPath, targetHeight);
  HalFile file;
  bool drawn = false;
  if (!thumbPath.empty() && Storage.openFileForRead("CRSL", thumbPath, file)) {
    Bitmap bitmap(file);
    if (bitmap.parseHeaders() == BmpReaderError::Ok) {
      renderer.drawPerspectiveBitmap(bitmap, bbox.x, bbox.y, bbox.width, hL, hR);
      drawn = true;
    }
    file.close();
  }
  drawPerspectiveOutline(renderer, bbox, hL, hR, !drawn);
}

void drawCenterCover(GfxRenderer& renderer, const Rect& cover, const RecentBook& book, const int targetHeight) {
  if (cover.width <= 0 || cover.height <= 0) return;
  const std::string thumbPath =
      book.coverBmpPath.empty() ? std::string() : UITheme::getCoverThumbPath(book.coverBmpPath, targetHeight);
  if (thumbPath.empty() || !Storage.exists(thumbPath.c_str())) {
    BaseTheme::drawCoverPlaceholder(renderer, cover);
    return;
  }
  HalFile file;
  if (Storage.openFileForRead("CRSL", thumbPath, file)) {
    Bitmap bitmap(file);
    if (bitmap.parseHeaders() == BmpReaderError::Ok) {
      // A cover wider than the 0.6 aspect the slot is sized for (the thumbnail
      // keeps the book's own aspect) would otherwise blit past the slot, the
      // white separator and the focus ring, so fit it to the box like the
      // side tiles' keystones.
      renderer.drawPerspectiveBitmap(bitmap, cover.x, cover.y, cover.width, cover.height, cover.height);
      file.close();
      return;
    }
    file.close();
  }
  BaseTheme::drawCoverPlaceholder(renderer, cover);
}

void drawTitle(GfxRenderer& renderer, const Rect& content, const Geometry& g, const RecentBook& book) {
  if (book.title.empty() || g.titleWidth <= 0) return;
  const std::vector<std::string> lines = renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), g.titleWidth,
                                                              AaluCarouselLayout::kTitleLines, EpdFontFamily::BOLD);
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  int y = content.y + g.titleY;
  for (const auto& line : lines) {
    const int width = renderer.getTextWidth(UI_12_FONT_ID, line.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, content.x + (content.width - width) / 2, y, line.c_str(), true,
                      EpdFontFamily::BOLD);
    y += lineHeight;
  }
}

// The row of further recents: the recents past the flow's five, on the shelf's
// thumbnail painting (a cover, its reading progress, and a wrapped title).
void drawRow(GfxRenderer& renderer, const Rect& content, const Geometry& g, const std::vector<RecentBook>& recents) {
  const int count = rowTileCount(g, static_cast<int>(recents.size()));
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  for (int i = 0; i < count; ++i) {
    const RecentBook& book = recents[AaluCarouselLayout::kVisibleCovers + i];
    const Rect slot = rowSlotRect(content, g, i);
    const Rect cover = rowCoverRect(content, g, i);
    const std::string thumbPath =
        book.coverBmpPath.empty() ? std::string() : UITheme::getCoverThumbPath(book.coverBmpPath, g.rowCoverHeight);
    if (thumbPath.empty() || !Storage.exists(thumbPath.c_str())) {
      BaseTheme::drawCoverPlaceholder(renderer, cover);
    } else {
      HomeRenderer::drawShelfTile(renderer, cover.x, cover.y, cover.width, cover.height, thumbPath, 1);
    }
    HomeRenderer::drawTileProgressBar(renderer, cover.x, cover.y, cover.width, cover.height,
                                      HomeProgressCache::getInstance().getProgress(book.path));
    if (book.title.empty()) continue;
    // Sized from the font, not a hand-written slot: a title slot shorter than
    // its line is the bug d58063f9 fixed on the flat home's row.
    const std::vector<std::string> lines =
        renderer.wrappedText(UI_10_FONT_ID, book.title.c_str(), slot.width, AaluCarouselLayout::kRowTitleLines);
    int y = slot.y + g.rowCoverHeight + AaluCarouselLayout::kRowTitleGap;
    for (const auto& line : lines) {
      const int width = renderer.getTextWidth(UI_10_FONT_ID, line.c_str());
      renderer.drawText(UI_10_FONT_ID, slot.x + (slot.width - width) / 2, y, line.c_str());
      y += lineHeight;
    }
  }
}

// The selected book's description, in the small font, left-aligned and clipped
// to its band: as many lines as the band holds, measured from the font rather
// than a hand-written slot.
void drawDescription(GfxRenderer& renderer, const Rect& content, const Geometry& g, const std::string& description) {
  if (!g.descriptionVisible || description.empty() || g.descriptionWidth <= 0) return;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int maxLines = lineHeight > 0 ? g.descriptionHeight / lineHeight : 0;
  if (maxLines <= 0) return;
  const std::vector<std::string> lines =
      renderer.wrappedText(UI_10_FONT_ID, description.c_str(), g.descriptionWidth, maxLines);
  int y = content.y + g.descriptionY;
  const int x = content.x + AaluCarouselLayout::kTitleSidePadding;
  for (const auto& line : lines) {
    renderer.drawText(UI_10_FONT_ID, x, y, line.c_str());
    y += lineHeight;
  }
}

void drawEmpty(const GfxRenderer& renderer, const Rect& content, const Geometry& g) {
  const Rect band{content.x + AaluHomeLayout::kRuleInset, content.y + g.centerY,
                  content.width - 2 * AaluHomeLayout::kRuleInset,
                  g.centerHeight + AaluCarouselLayout::kTitleGapTop +
                      AaluCarouselLayout::kTitleLines * renderer.getLineHeight(UI_12_FONT_ID)};
  if (band.width <= 0 || band.height <= 0) return;
  renderer.drawRect(band.x, band.y, band.width, band.height, true);

  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int hintHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int titleY = band.y + (band.height - titleHeight - hintHeight - 8) / 2;
  UITheme::drawCenteredText(renderer, band, UI_12_FONT_ID, titleY, tr(STR_NO_OPEN_BOOK), true, EpdFontFamily::BOLD);
  UITheme::drawCenteredText(renderer, band, UI_10_FONT_ID, titleY + titleHeight + 8, tr(STR_START_READING));
}

}  // namespace

AaluCarouselTheme::~AaluCarouselTheme() { freeTiles(); }

void AaluCarouselTheme::freeTiles() const {
  for (SideTile& tile : tiles) {
    if (tile.packed != nullptr) {
      free(tile.packed);
      tile.packed = nullptr;
    }
    tile.bytes = 0;
    tile.width = 0;
    tile.height = 0;
    tile.hL = 0;
    tile.hR = 0;
    tile.bookPath.clear();
  }
}

Rect AaluCarouselTheme::carouselHomeCoverBand(const Rect& content, const int recentCount,
                                              const GfxRenderer& renderer) const {
  const Geometry g = geometryFor(content, renderer, recentCount, !description.empty());
  if (!g.visible) return Rect{};
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int top = g.centerY - AaluCarouselLayout::kSlotFrame;
  int bottom = g.titleY + AaluCarouselLayout::kTitleLines * lineHeight;
  if (g.rowVisible) bottom = g.rowY + g.rowHeight;
  if (g.descriptionVisible) bottom = g.descriptionY + g.descriptionHeight;
  return Rect{content.x, content.y + top, content.width, bottom - top};
}

Rect AaluCarouselTheme::carouselHomeSlotRect(const Rect& content, const int offset, const GfxRenderer& renderer) const {
  // The flow does not move with the band below it, so the description cannot
  // change a slot; only the row's presence and the band's bottom follow it.
  const Geometry g = geometryFor(content, renderer, 0, false);
  if (!g.visible) return Rect{};
  return rectOf(content, AaluCarouselLayout::slotBox(g, offset));
}

Rect AaluCarouselTheme::carouselHomeRowRect(const Rect& content, const int index, const int recentCount,
                                            const GfxRenderer& renderer) const {
  const Geometry g = geometryFor(content, renderer, recentCount, !description.empty());
  if (!g.rowVisible || index < 0 || index >= AaluCarouselLayout::kRowSlots) return Rect{};
  return rowSlotRect(content, g, index);
}

void AaluCarouselTheme::prepareCarouselSelection(const std::string& bookPath) const {
  if (bookPath == descriptionBookPath) return;
  descriptionBookPath = bookPath;
  description = bookPath.empty() ? std::string() : readDescription(bookPath);
}

int AaluCarouselTheme::homeCoverThumbHeight(const GfxRenderer& renderer, const int index) const {
  // The row's covers are cached at the height they are drawn at; the flow's at
  // the centre cover's. `recentCount` only needs to be past the flow for the
  // row's height, which does not depend on how many recents the row holds. A
  // description hides the row without resizing it, so it is not consulted: the
  // row's thumbnail is cached for the height it is drawn at when it is drawn.
  const int recentCount = index >= AaluCarouselLayout::kVisibleCovers ? AaluCarouselLayout::kVisibleCovers + 1 : 0;
  const Geometry g = geometryFor(UITheme::getContentArea(renderer), renderer, recentCount, false);
  if (!g.visible) return 0;
  return index >= AaluCarouselLayout::kVisibleCovers ? (g.rowVisible ? g.rowCoverHeight : 0) : g.centerHeight;
}

void AaluCarouselTheme::drawSideTileCached(GfxRenderer& renderer, const int slot, const Rect& bbox,
                                           const RecentBook& book, const int hL, const int hR,
                                           const int targetHeight) const {
  if (slot < 0 || slot >= kSideSlots) return;
  SideTile& tile = tiles[slot];
  const size_t needed = renderer.getRegionByteSize(bbox.x, bbox.y, bbox.width, bbox.height);

  if (tile.packed != nullptr && tile.bookPath == book.path && tile.width == bbox.width && tile.height == bbox.height &&
      tile.hL == hL && tile.hR == hR && tile.bytes == needed) {
    if (renderer.copyBufferToRegion(bbox.x, bbox.y, bbox.width, bbox.height, tile.packed, tile.bytes)) return;
  }

  renderer.fillRect(bbox.x, bbox.y, bbox.width, bbox.height, false);
  drawPerspectiveCoverInto(renderer, bbox, book, hL, hR, targetHeight);

  if (needed == 0) return;
  if (tile.packed != nullptr && tile.bytes != needed) {
    free(tile.packed);
    tile.packed = nullptr;
  }
  if (tile.packed == nullptr) {
    tile.packed = static_cast<uint8_t*>(malloc(needed));
    if (tile.packed == nullptr) {
      tile.bytes = 0;
      tile.bookPath.clear();
      return;
    }
  }
  tile.bytes = needed;
  tile.width = bbox.width;
  tile.height = bbox.height;
  tile.hL = hL;
  tile.hR = hR;
  tile.bookPath = book.path;
  if (!renderer.copyRegionToBuffer(bbox.x, bbox.y, bbox.width, bbox.height, tile.packed, tile.bytes)) {
    free(tile.packed);
    tile.packed = nullptr;
    tile.bytes = 0;
    tile.bookPath.clear();
  }
}

void AaluCarouselTheme::drawCarouselHomeCover(GfxRenderer& renderer, const Rect& content,
                                              const std::vector<RecentBook>& recents, const int centerIndex,
                                              const bool focused, const int rowFocused, bool& coverRendered,
                                              bool& coverBufferStored, bool& bufferRestored,
                                              std::function<bool()> storeCoverBuffer) const {
  const Geometry g = geometryFor(content, renderer, static_cast<int>(recents.size()), !description.empty());
  if (!g.visible) return;

  const int count = static_cast<int>(recents.size());
  int cur = 0;
  if (!bufferRestored) {
    if (count == 0) {
      drawEmpty(renderer, content, g);
    } else {
      const int n = std::min(AaluCarouselLayout::kVisibleCovers, count);
      cur = centerIndex % n;
      if (cur < 0) cur += n;
      const int targetHeight = g.centerHeight;

      // Far slots first, then the near ones, so the near covers overlap the far
      // ones and the centre cover paints over both.
      static constexpr int kOffsets[4] = {-2, 2, -1, 1};
      for (const int offset : kOffsets) {
        if (offset >= n || -offset >= n) continue;
        const int index = ((cur + offset) % n + n) % n;
        const AaluCarouselLayout::SlotBox box = AaluCarouselLayout::slotBox(g, offset);
        drawSideTileCached(renderer, cacheIndex(offset), rectOf(content, box), recents[index], box.hL, box.hR,
                           targetHeight);
      }

      const Rect center = rectOf(content, AaluCarouselLayout::slotBox(g, 0));
      constexpr int kCenterFrame = 5;
      renderer.fillRect(center.x - kCenterFrame, center.y - kCenterFrame, center.width + 2 * kCenterFrame,
                        center.height + 2 * kCenterFrame, false);
      const RecentBook& centerBook = recents[cur];
      drawCenterCover(renderer, center, centerBook, targetHeight);
      HomeRenderer::drawTileProgressBar(renderer, center.x, center.y, center.width, center.height,
                                        HomeProgressCache::getInstance().getProgress(centerBook.path));
      drawTitle(renderer, content, g, centerBook);
      drawDescription(renderer, content, g, description);
      drawRow(renderer, content, g, recents);
    }
    coverBufferStored = storeCoverBuffer();
    coverRendered = coverBufferStored;
  }

  // Focus outlines are always drawn, restored snapshot or not: the user's focus
  // must still be visible when the snapshot allocation failed and the band is
  // repainted every frame instead.
  if (focused && count > 0) {
    const Rect center = rectOf(content, AaluCarouselLayout::slotBox(g, 0));
    renderer.drawRoundedRect(center.x - 2, center.y - 2, center.width + 4, center.height + 4, 2, 6, true);
  } else if (rowFocused >= 0 && rowFocused < rowTileCount(g, count)) {
    const Rect cover = rowCoverRect(content, g, rowFocused);
    renderer.drawRoundedRect(cover.x - 2, cover.y - 2, cover.width + 4, cover.height + 4, 2, 6, true);
  }
}
