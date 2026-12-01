#include "AaluFlatTheme.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "AaluFlatLayout.h"
#include "RecentBooksStore.h"
#include "components/HomeProgressCache.h"
#include "components/HomeRenderer.h"
#include "components/UITheme.h"
#include "components/icons/blocks.h"
#include "components/icons/book.h"
#include "components/icons/bookmark.h"
#include "components/icons/folder.h"
#include "components/icons/hotspot.h"
#include "components/icons/library.h"
#include "components/icons/recent.h"
#include "components/icons/settings2.h"
#include "components/icons/transfer.h"
#include "components/icons/wifi.h"
#include "fontIds.h"

namespace {

using AaluFlatLayout::Geometry;

constexpr int kMenuCornerRadius = 6;
constexpr char kLogTag[] = "FLAT";

const uint8_t* iconForName(const UIIcon icon) {
  switch (icon) {
    case UIIcon::Folder:
      return FolderIcon;
    case UIIcon::Book:
      return BookIcon;
    case UIIcon::Recent:
      return RecentIcon;
    case UIIcon::Settings:
      return Settings2Icon;
    case UIIcon::Transfer:
      return TransferIcon;
    case UIIcon::Library:
      return LibraryIcon;
    case UIIcon::Plugins:
      return BlocksIcon;
    case UIIcon::Wifi:
      return WifiIcon;
    case UIIcon::Hotspot:
      return HotspotIcon;
    case UIIcon::Bookmark:
      return BookmarkIcon;
    case UIIcon::Blocks:
      return BlocksIcon;
    default:
      return nullptr;
  }
}

// Local geometry: the theme's own draw code and its BaseTheme::flatHome*Rect
// overrides both build rects through these, so a tap cannot land off the tile
// that was painted.
Geometry geometryFor(const Rect& content, const int lineHeight) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return AaluFlatLayout::compute(content.height, metrics.homeTopPadding, metrics.buttonHintsHeight, lineHeight);
}

Rect coverBandRect(const Rect& content, const Geometry& g) {
  if (!g.visible) return Rect{};
  return Rect{content.x, content.y + g.originY, content.width, g.heroHeight + g.bandGap + g.rowHeight};
}

Rect heroCoverRect(const Rect& content, const Geometry& g) {
  if (!g.visible) return Rect{};
  return Rect{content.x + g.heroPadding, content.y + g.originY, g.heroWidth, g.heroHeight};
}

Rect thumbTileRect(const Rect& content, const Geometry& g, const int index) {
  if (!g.visible) return Rect{};
  return Rect{content.x + AaluFlatLayout::thumbTileX(content.width, g.thumbWidth, g.thumbGap, index),
              content.y + g.rowY, g.thumbWidth, g.rowHeight};
}

// The shelf's focus outline, reused so the home and the shelf mark the focused
// tile the same way.
void drawFocusOutline(const GfxRenderer& renderer, const Rect& cover) {
  if (cover.width <= 0 || cover.height <= 0) return;
  renderer.drawRoundedRect(cover.x - 2, cover.y - 2, cover.width + 4, cover.height + 4, 2, 6, true);
}

// Cover for one tile, at the height the thumbnail was cached at. A missing or
// unreadable thumbnail leaves the shared cover placeholder rather than a blank
// slot, and a series stack gets the shelf's ghost layers plus count badge.
void drawTileCover(GfxRenderer& renderer, const Rect& cover, const FlatHomeTile& tile, const int coverHeight) {
  if (tile.members.empty() || cover.width <= 0 || cover.height <= 0) return;
  const std::string& coverBmpPath = tile.members.front()->coverBmpPath;
  if (coverBmpPath.empty()) {
    BaseTheme::drawCoverPlaceholder(renderer, cover);
    return;
  }
  const std::string thumbPath = UITheme::getCoverThumbPath(coverBmpPath, coverHeight);
  if (!Storage.exists(thumbPath.c_str())) {
    BaseTheme::drawCoverPlaceholder(renderer, cover);
    return;
  }
  HomeRenderer::drawShelfTile(renderer, cover.x, cover.y, cover.width, cover.height, thumbPath, tile.stackSize);
}

// A series stack is labelled with its series, a single book with its title.
std::string tileLabel(const FlatHomeTile& tile) {
  if (tile.members.empty()) return {};
  if (tile.stackSize > 1 && !tile.seriesName.empty()) return tile.seriesName;
  return tile.members.front()->title;
}

void drawHero(GfxRenderer& renderer, const Rect& content, const Geometry& g, const FlatHomeTile& tile) {
  if (tile.members.empty()) return;
  const RecentBook& book = *tile.members.front();
  const Rect cover = heroCoverRect(content, g);
  // The hero is never a stack: the row below carries the stack affordances.
  drawTileCover(renderer, cover, tile, g.heroHeight);

  const int metaX = cover.x + cover.width + g.heroPadding;
  const int metaWidth = content.x + content.width - g.heroPadding - metaX;
  if (metaWidth <= 0) return;

  const int titleLineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);

  int textY = cover.y + 6;
  if (!book.title.empty()) {
    const auto titleLines =
        renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), metaWidth, /*maxLines=*/2, EpdFontFamily::BOLD);
    for (const auto& line : titleLines) {
      renderer.drawText(UI_12_FONT_ID, metaX, textY, line.c_str(), true, EpdFontFamily::BOLD);
      textY += titleLineHeight + 2;
    }
    textY += 4;
  }

  if (!book.author.empty()) {
    const std::string author = renderer.truncatedText(UI_10_FONT_ID, book.author.c_str(), metaWidth);
    renderer.drawText(UI_10_FONT_ID, metaX, textY, author.c_str());
    textY += lineHeight + 4;
  }

  if (!tile.seriesName.empty()) {
    // Series and index stack: "The Empyrean · Book 2" on one line clipped the
    // index off the right edge for any long series name.
    const std::string series =
        renderer.truncatedText(UI_10_FONT_ID, tile.seriesName.c_str(), metaWidth, EpdFontFamily::ITALIC);
    renderer.drawText(UI_10_FONT_ID, metaX, textY, series.c_str(), true, EpdFontFamily::ITALIC);
    textY += lineHeight + 2;
    if (!tile.seriesIndex.empty()) {
      char indexBuf[32];
      std::snprintf(indexBuf, sizeof(indexBuf), "%s %s", tr(STR_BOOK), tile.seriesIndex.c_str());
      const std::string indexLine = renderer.truncatedText(UI_10_FONT_ID, indexBuf, metaWidth, EpdFontFamily::ITALIC);
      renderer.drawText(UI_10_FONT_ID, metaX, textY, indexLine.c_str(), true, EpdFontFamily::ITALIC);
      textY += lineHeight + 10;
    } else {
      textY += 8;
    }
  } else {
    textY += 8;
  }

  const int8_t progress = HomeProgressCache::getInstance().getProgress(book.path);
  if (progress < 0) return;

  // Plain outlined bar with a percentage label -- the reading-progress idiom
  // the shelf and the classic home already use.
  constexpr int kBarHeight = 10;
  constexpr int kLabelGap = 8;
  const int clamped = progress > 100 ? 100 : progress;
  if (textY + kBarHeight > cover.y + cover.height - 4) return;
  char percentStr[8];
  std::snprintf(percentStr, sizeof(percentStr), "%d%%", clamped);
  const int labelWidth = renderer.getTextWidth(UI_10_FONT_ID, percentStr, EpdFontFamily::BOLD);
  const int barWidth = std::max(0, metaWidth - labelWidth - kLabelGap);
  if (barWidth <= 0) return;

  renderer.drawRect(metaX, textY, barWidth, kBarHeight, true);
  const int fillWidth = (barWidth - 2) * clamped / 100;
  if (fillWidth > 0) renderer.fillRect(metaX + 1, textY + 1, fillWidth, kBarHeight - 2, true);
  renderer.drawText(UI_10_FONT_ID, metaX + barWidth + kLabelGap, textY + (kBarHeight - lineHeight) / 2 - 1, percentStr,
                    true, EpdFontFamily::BOLD);
}

void drawDivider(const GfxRenderer& renderer, const Rect& content, const Geometry& g) {
  const int y = content.y + g.originY + g.heroHeight + g.bandGap / 2;
  renderer.drawLine(content.x + AaluFlatLayout::kRuleInset, y, content.x + content.width - AaluFlatLayout::kRuleInset,
                    y);
}

void drawEmpty(const GfxRenderer& renderer, const Rect& content, const Geometry& g) {
  const Rect band = coverBandRect(content, g);
  const Rect box{band.x + AaluFlatLayout::kRuleInset, band.y, band.width - 2 * AaluFlatLayout::kRuleInset, band.height};
  if (box.width <= 0 || box.height <= 0) return;
  renderer.drawRect(box.x, box.y, box.width, box.height, true);

  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int hintHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int titleY = box.y + (box.height - titleHeight - hintHeight - 8) / 2;
  UITheme::drawCenteredText(renderer, box, UI_12_FONT_ID, titleY, tr(STR_NO_OPEN_BOOK), true, EpdFontFamily::BOLD);
  UITheme::drawCenteredText(renderer, box, UI_10_FONT_ID, titleY + titleHeight + 8, tr(STR_START_READING));
}

}  // namespace

Rect AaluFlatTheme::flatHomeCoverBand(const Rect& content, const GfxRenderer& renderer) const {
  return coverBandRect(content, geometryFor(content, renderer.getLineHeight(UI_10_FONT_ID)));
}

Rect AaluFlatTheme::flatHomeHeroRect(const Rect& content, const GfxRenderer& renderer) const {
  return heroCoverRect(content, geometryFor(content, renderer.getLineHeight(UI_10_FONT_ID)));
}

Rect AaluFlatTheme::flatHomeThumbRect(const Rect& content, const int index, const int,
                                      const GfxRenderer& renderer) const {
  return thumbTileRect(content, geometryFor(content, renderer.getLineHeight(UI_10_FONT_ID)), index);
}

Rect AaluFlatTheme::flatHomeMenuBand(const Rect& content) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (content.height <= 0) return Rect{};
  return Rect{content.x, content.y + content.height - metrics.buttonHintsHeight - AaluFlatLayout::kMenuBandHeight,
              content.width, AaluFlatLayout::kMenuBandHeight};
}

Rect AaluFlatTheme::flatHomeMenuTileRect(const Rect& menuBand, const int index, const int count) const {
  if (count <= 0 || menuBand.width <= 0) return Rect{};
  const AaluFlatLayout::MenuTile tile = AaluFlatLayout::menuTile(menuBand.x, menuBand.width, index, count);
  return Rect{tile.x, menuBand.y, tile.width, menuBand.height};
}

int AaluFlatTheme::homeCoverThumbHeight(const GfxRenderer& renderer, const int index) const {
  const Geometry g = geometryFor(UITheme::getContentArea(renderer), renderer.getLineHeight(UI_10_FONT_ID));
  if (!g.visible) return 0;
  return index == 0 ? g.heroHeight : g.thumbCoverHeight;
}

void AaluFlatTheme::drawFlatHomeCover(GfxRenderer& renderer, const Rect& content,
                                      const std::vector<FlatHomeTile>& tiles, const int selectorIndex,
                                      bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                                      std::function<bool()> storeCoverBuffer) const {
  const Geometry g = geometryFor(content, renderer.getLineHeight(UI_10_FONT_ID));
  if (!g.visible) return;

  if (!bufferRestored) {
    if (tiles.empty() || tiles.front().members.empty()) {
      drawEmpty(renderer, content, g);
    } else {
      drawHero(renderer, content, g, tiles.front());
      if (tiles.size() > 1) {
        drawDivider(renderer, content, g);
        // The row's tiles carry their series stack: ghost layers and the count
        // badge come from HomeRenderer::drawShelfTile, as on the shelf.
        for (size_t i = 1; i < tiles.size(); ++i) {
          const Rect tile = thumbTileRect(content, g, static_cast<int>(i) - 1);
          const Rect cover{tile.x, tile.y, tile.width, g.thumbCoverHeight};
          drawTileCover(renderer, cover, tiles[i], g.thumbCoverHeight);
          if (tiles[i].stackSize <= 1 && !tiles[i].members.empty()) {
            HomeRenderer::drawTileProgressBar(
                renderer, cover.x, cover.y, cover.width, cover.height,
                HomeProgressCache::getInstance().getProgress(tiles[i].members.front()->path));
          }
          const std::string label = tileLabel(tiles[i]);
          if (!label.empty()) {
            const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
            const std::vector<std::string> lines =
                renderer.wrappedText(UI_10_FONT_ID, label.c_str(), tile.width, /*maxLines=*/2);
            int lineY = tile.y + g.thumbCoverHeight + g.thumbTitleGap;
            for (const auto& line : lines) {
              const int lineWidth = renderer.getTextWidth(UI_10_FONT_ID, line.c_str());
              renderer.drawText(UI_10_FONT_ID, tile.x + (tile.width - lineWidth) / 2, lineY, line.c_str());
              lineY += lineHeight;
            }
          }
        }
      }
    }
    coverBufferStored = storeCoverBuffer();
    coverRendered = coverBufferStored;
  }

  // The focus outline is always drawn, restored snapshot or not: when the
  // snapshot allocation fails the band is repainted every frame instead, and
  // the user's focus must still be visible.
  if (tiles.empty()) return;
  if (selectorIndex == 0) {
    drawFocusOutline(renderer, heroCoverRect(content, g));
  } else if (selectorIndex > 0 && selectorIndex < static_cast<int>(tiles.size())) {
    const Rect tile = thumbTileRect(content, g, selectorIndex - 1);
    drawFocusOutline(renderer, Rect{tile.x, tile.y, tile.width, g.thumbCoverHeight});
  }
}

void AaluFlatTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, const int buttonCount, const int selectedIndex,
                                   const std::function<std::string(int index)>& buttonLabel,
                                   const std::function<UIIcon(int index)>& rowIcon) const {
  if (buttonCount <= 0) return;

  // Rules framing the band, inset to the same channel as the hero divider.
  const int lineX1 = rect.x + AaluFlatLayout::kRuleInset;
  const int lineX2 = rect.x + rect.width - AaluFlatLayout::kRuleInset;
  renderer.drawLine(lineX1, rect.y, lineX2, rect.y);
  renderer.drawLine(lineX1, rect.y + rect.height - 1, lineX2, rect.y + rect.height - 1);

  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentHeight = AaluFlatLayout::kMenuIconSize + AaluFlatLayout::kMenuIconLabelGap + lineHeight;
  for (int i = 0; i < buttonCount; ++i) {
    const Rect tile = flatHomeMenuTileRect(rect, i, buttonCount);
    if (tile.width <= 0) continue;

    if (i == selectedIndex) {
      renderer.fillRoundedRect(tile.x + 2, tile.y + 2, tile.width - 4, tile.height - 4, kMenuCornerRadius,
                               Color::LightGray);
    }

    const int iconY = tile.y + (tile.height - contentHeight) / 2;
    const uint8_t* icon = iconForName(rowIcon(i));
    if (icon != nullptr) {
      renderer.drawIcon(icon, tile.x + (tile.width - AaluFlatLayout::kMenuIconSize) / 2, iconY,
                        AaluFlatLayout::kMenuIconSize);
    }

    // Small label font, not UI_10: "Browse Files" and "File Transfer" are 118 px
    // at UI_10 but only 94 px here, so these four names fit a tile that is
    // 104 px wide without an ellipsis. The AALU skin already labels its hint
    // band and sub-headers in this font.
    // Truncated to the tile plus the gap either side of it: two adjacent labels
    // then touch at most, never overlap, and a band that has to hold five
    // entries (a Plugins/OPDS slot) still keeps its labels inside it.
    const int labelMaxWidth = tile.width + AaluFlatLayout::kMenuTileGap;
    const std::string label = renderer.truncatedText(SMALL_FONT_ID, buttonLabel(i).c_str(), labelMaxWidth);
    renderer.drawText(SMALL_FONT_ID, tile.x + (tile.width - renderer.getTextWidth(SMALL_FONT_ID, label.c_str())) / 2,
                      iconY + AaluFlatLayout::kMenuIconSize + AaluFlatLayout::kMenuIconLabelGap, label.c_str());
  }
}
