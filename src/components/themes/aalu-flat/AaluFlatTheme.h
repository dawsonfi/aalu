#pragma once

#include "components/themes/aalu/AaluTheme.h"

class GfxRenderer;

namespace AaluFlatMetrics {
// AALU's skin unchanged, with the flat home's four recents (one hero plus a
// three-tile thumbnail row) where the Classic slot would load one.
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = AaluMetrics::values;
  v.homeRecentBooksCount = 4;
  return v;
}();
}  // namespace AaluFlatMetrics

// AALU's skin (inherited from AaluTheme) plus AALU's own home layout: a hero
// card above a single row of three cover tiles above a horizontal menu band.
class AaluFlatTheme : public AaluTheme {
 public:
  HomeLayout homeLayout() const override { return HomeLayout::Flat; }

  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<std::string(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  void drawFlatHomeCover(GfxRenderer& renderer, const Rect& content, const std::vector<FlatHomeTile>& tiles,
                         int selectorIndex, bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                         std::function<bool()> storeCoverBuffer) const override;

  Rect flatHomeCoverBand(const Rect& content, const GfxRenderer& renderer) const override;
  Rect flatHomeMenuBand(const Rect& content) const override;
  Rect flatHomeHeroRect(const Rect& content, const GfxRenderer& renderer) const override;
  Rect flatHomeThumbRect(const Rect& content, int index, int count, const GfxRenderer& renderer) const override;
  Rect flatHomeMenuTileRect(const Rect& menuBand, int index, int count) const override;

  int homeCoverThumbHeight(const GfxRenderer& renderer, int index) const override;
};
