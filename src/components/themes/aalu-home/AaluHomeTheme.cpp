#include "AaluHomeTheme.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <string>

#include "AaluHomeLayout.h"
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

constexpr int kMenuCornerRadius = 6;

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

}  // namespace

Rect AaluHomeTheme::homeMenuBand(const Rect& content) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (content.height <= 0) return Rect{};
  return Rect{content.x, content.y + content.height - metrics.buttonHintsHeight - AaluHomeLayout::kMenuBandHeight,
              content.width, AaluHomeLayout::kMenuBandHeight};
}

Rect AaluHomeTheme::homeMenuTileRect(const Rect& menuBand, const int index, const int count) const {
  if (count <= 0 || menuBand.width <= 0) return Rect{};
  const AaluHomeLayout::MenuTile tile = AaluHomeLayout::menuTile(menuBand.x, menuBand.width, index, count);
  return Rect{tile.x, menuBand.y, tile.width, menuBand.height};
}

void AaluHomeTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, const int buttonCount, const int selectedIndex,
                                   const std::function<std::string(int index)>& buttonLabel,
                                   const std::function<UIIcon(int index)>& rowIcon) const {
  if (buttonCount <= 0) return;

  // Rules framing the band, inset to the same channel as the divider between
  // the cover band and this one.
  const int lineX1 = rect.x + AaluHomeLayout::kRuleInset;
  const int lineX2 = rect.x + rect.width - AaluHomeLayout::kRuleInset;
  renderer.drawLine(lineX1, rect.y, lineX2, rect.y);
  renderer.drawLine(lineX1, rect.y + rect.height - 1, lineX2, rect.y + rect.height - 1);

  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int contentHeight = AaluHomeLayout::kMenuIconSize + AaluHomeLayout::kMenuIconLabelGap + lineHeight;
  for (int i = 0; i < buttonCount; ++i) {
    const Rect tile = homeMenuTileRect(rect, i, buttonCount);
    if (tile.width <= 0) continue;

    if (i == selectedIndex) {
      renderer.fillRoundedRect(tile.x + 2, tile.y + 2, tile.width - 4, tile.height - 4, kMenuCornerRadius,
                               Color::LightGray);
    }

    const int iconY = tile.y + (tile.height - contentHeight) / 2;
    const uint8_t* icon = iconForName(rowIcon(i));
    if (icon != nullptr) {
      renderer.drawIcon(icon, tile.x + (tile.width - AaluHomeLayout::kMenuIconSize) / 2, iconY,
                        AaluHomeLayout::kMenuIconSize);
    }

    // Small label font, not UI_10: "Browse Files" and "File Transfer" are 118 px
    // at UI_10 but only 94 px here, so these four names fit a tile that is
    // 104 px wide without an ellipsis. The AALU skin already labels its hint
    // band and sub-headers in this font.
    // Truncated to the tile plus the gap either side of it: two adjacent labels
    // then touch at most, never overlap, and a band that has to hold five
    // entries (a Plugins/OPDS slot) still keeps its labels inside it.
    const int labelMaxWidth = tile.width + AaluHomeLayout::kMenuTileGap;
    const std::string label = renderer.truncatedText(SMALL_FONT_ID, buttonLabel(i).c_str(), labelMaxWidth);
    renderer.drawText(SMALL_FONT_ID, tile.x + (tile.width - renderer.getTextWidth(SMALL_FONT_ID, label.c_str())) / 2,
                      iconY + AaluHomeLayout::kMenuIconSize + AaluHomeLayout::kMenuIconLabelGap, label.c_str());
  }
}
