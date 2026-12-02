#pragma once

#include <functional>
#include <string>

#include "components/themes/aalu/AaluTheme.h"

class GfxRenderer;

// AALU's skin plus the horizontal menu band its home layouts share. The Flat
// and Carousel homes differ only in the cover band above it; both take their
// touch tiles from homeMenuBand()/homeMenuTileRect(), so a tap lands on the
// tile drawButtonMenu() painted.
class AaluHomeTheme : public AaluTheme {
 public:
  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<std::string(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  Rect homeMenuBand(const Rect& content) const override;
  Rect homeMenuTileRect(const Rect& menuBand, int index, int count) const override;
};
