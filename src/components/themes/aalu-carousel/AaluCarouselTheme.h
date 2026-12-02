#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "components/themes/aalu-carousel/AaluCarouselLayout.h"
#include "components/themes/aalu-home/AaluHomeTheme.h"

class GfxRenderer;
struct RecentBook;
struct Rect;

namespace AaluCarouselMetrics {
// AALU's skin unchanged, with the recents the carousel home shows: the flow's
// five covers plus the row of up to three beneath it (AaluCarouselLayout).
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = AaluMetrics::values;
  v.homeRecentBooksCount = AaluCarouselLayout::kVisibleCovers + AaluCarouselLayout::kRowSlots;
  return v;
}();
}  // namespace AaluCarouselMetrics

// AALU's skin and menu band (inherited from AaluHomeTheme) plus AALU's own home
// layout: a five-cover flow with the selected cover centred, its reading
// progress and its title beneath it, a row of the next three recents below
// that, and the shared menu band.
class AaluCarouselTheme : public AaluHomeTheme {
 public:
  ~AaluCarouselTheme() override;

  HomeLayout homeLayout() const override { return HomeLayout::Carousel; }

  Rect carouselHomeCoverBand(const Rect& content, int recentCount, const GfxRenderer& renderer) const override;
  Rect carouselHomeSlotRect(const Rect& content, int offset, const GfxRenderer& renderer) const override;
  Rect carouselHomeRowRect(const Rect& content, int index, int recentCount, const GfxRenderer& renderer) const override;
  void prepareCarouselSelection(const std::string& bookPath) const override;
  void drawCarouselHomeCover(GfxRenderer& renderer, const Rect& content, const std::vector<RecentBook>& recents,
                             int centerIndex, bool focused, int rowFocused, bool& coverRendered,
                             bool& coverBufferStored, bool& bufferRestored,
                             std::function<bool()> storeCoverBuffer) const override;

  int homeCoverThumbHeight(const GfxRenderer& renderer, int index) const override;

 private:
  // Packed framebuffer bytes of one side slot, keyed by the book and the slot's
  // box so a re-render of the same flow reuses them. Four slots: offsets -2, -1,
  // +1, +2. Mutable because the drawing entry point is const.
  struct SideTile {
    uint8_t* packed = nullptr;
    size_t bytes = 0;
    int width = 0;
    int height = 0;
    int hL = 0;
    int hR = 0;
    std::string bookPath;
  };
  static constexpr int kSideSlots = 4;

  void freeTiles() const;
  void drawSideTileCached(GfxRenderer& renderer, int slot, const Rect& bbox, const RecentBook& book, int hL, int hR,
                          int targetHeight) const;
  mutable SideTile tiles[kSideSlots];

  // The selected book's description, resolved once per selection by
  // prepareCarouselSelection(). It decides the band below the title, so the
  // geometry and the painter must both read the same text. Mutable because the
  // drawing and geometry entry points are const.
  mutable std::string descriptionBookPath;
  mutable std::string description;
};
