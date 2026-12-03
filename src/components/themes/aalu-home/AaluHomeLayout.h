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

// The three-slot grid the AALU homes share for a row of covers: the flat home's
// thumbnail row and the carousel's row of further recents. Fixed-width slots
// centred in the content, whatever number of tiles the row actually holds.
constexpr int kRowColumns = 3;
constexpr int kRowTileWidth = 140;
constexpr int kRowTileGap = 20;

constexpr int rowX(const int contentWidth, const int tileWidth, const int tileGap) {
  const int total = kRowColumns * tileWidth + (kRowColumns - 1) * tileGap;
  return (contentWidth - total) / 2;
}

constexpr int rowTileX(const int contentWidth, const int tileWidth, const int tileGap, const int index) {
  return rowX(contentWidth, tileWidth, tileGap) + index * (tileWidth + tileGap);
}

// What a horizontal swipe does to the focused row of either AALU home, in
// slots. `dx` is the drag's travel in logical pixels, positive to the right
// (what MappedInputManager::SwipeDir::Left/Right maps to). A drag leftward pulls
// the next item in from the right, the same sense as the reader's page turn, so
// the sign lives here where a host test can hold it rather than at the call
// site. 0 (a tap, or a vertical drag) is no step.
constexpr int rowSwipeStep(const int dx) { return dx == 0 ? 0 : (dx < 0 ? 1 : -1); }

}  // namespace AaluHomeLayout
