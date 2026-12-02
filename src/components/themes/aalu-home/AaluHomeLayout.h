#pragma once

// The horizontal menu band AALU's home layouts share (Flat and Carousel): the
// entries split the band between the rule insets, under the skin's rounded-pill
// selection. The band's rules and the divider between a home's cover band and
// this band are inset to the same channel.
namespace AaluHomeLayout {

constexpr int kMenuBandHeight = 80;
constexpr int kRuleInset = 16;
constexpr int kMenuTileGap = 8;
constexpr int kMenuIconSize = 32;
constexpr int kMenuIconLabelGap = 6;

// Left edge and width of one menu tile. Four destinations and five (with the
// Plugins/OPDS slot configured) both fit.
struct MenuTile {
  int x;
  int width;
};

constexpr MenuTile menuTile(const int bandX, const int bandWidth, const int index, const int count) {
  const int totalGaps = kMenuTileGap * (count - 1);
  const int width = (bandWidth - kRuleInset * 2 - totalGaps) / count;
  return MenuTile{bandX + kRuleInset + index * (width + kMenuTileGap), width};
}

}  // namespace AaluHomeLayout
