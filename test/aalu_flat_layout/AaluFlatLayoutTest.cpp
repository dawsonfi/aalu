#include <gtest/gtest.h>

#include "lib/EpdFont/builtinFonts/ubuntu_10_regular.h"
#include "src/components/themes/aalu-flat/AaluFlatLayout.h"

// The flat home's band has to fit above the menu band on every panel the UI
// runs on, and the thumbnail grid has to stay a fixed three-column layout. The
// home screen itself only draws in Portrait (upstream applies the reading
// orientation in the reader), so the landscape numbers are checked here rather
// than on a screenshot.
namespace {

constexpr int kPortraitWidth = 480;
constexpr int kPortraitHeight = 800;
constexpr int kLandscapeWidth = 800;
constexpr int kLandscapeHeight = 480;
// AaluFlatMetrics inherits AaluMetrics' chrome.
constexpr int kTopPadding = 40;
constexpr int kButtonHintsHeight = 40;
// The theme derives the title slot from renderer.getLineHeight(UI_10_FONT_ID);
// UI_10_FONT_ID is the built-in ubuntu_10, whose advanceY is that line height.
const int kTitleLineHeight = ubuntu_10_regular.advanceY;

using AaluFlatLayout::compute;
using AaluFlatLayout::Geometry;

int bandBottom(const Geometry& g) { return g.originY + g.heroHeight + g.bandGap + g.rowHeight; }

int menuTop(const int contentHeight) { return contentHeight - kButtonHintsHeight - AaluFlatLayout::kMenuBandHeight; }

TEST(AaluFlatLayout, PortraitScalesTheBandToFitTheTwoLineTitle) {
  const Geometry g = compute(kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);

  EXPECT_TRUE(g.visible);
  // Two 24px title lines push the reference band to 648px, over the 640px a
  // 480x800 portrait leaves above its menu band: the band scales to 98%.
  EXPECT_EQ(g.scale, 98);
  EXPECT_EQ(g.heroHeight, 294);
  EXPECT_EQ(g.heroWidth, 196);
  EXPECT_EQ(g.thumbCoverHeight, 205);
  EXPECT_EQ(g.thumbWidth, 137);
  EXPECT_EQ(g.thumbTitleHeight, 2 * kTitleLineHeight * 98 / 100);
  EXPECT_EQ(g.rowHeight, 205 + g.thumbTitleGap + g.thumbTitleHeight);
  EXPECT_EQ(g.rowY, kTopPadding + 294 + g.bandGap);
}

TEST(AaluFlatLayout, PortraitBandClearsTheMenuBandAndTheButtonHints) {
  const Geometry g = compute(kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);

  EXPECT_LE(bandBottom(g), menuTop(kPortraitHeight));
}

TEST(AaluFlatLayout, ReferenceBandTouchesButDoesNotCrossTheMenuBandAtFullScale) {
  // The shortest panel the band keeps at scale 100 (300 + 84 + 210 + 6 + two
  // 24px title lines) leaves exactly the reference height above the menu band.
  const int kHeight = kTopPadding + kButtonHintsHeight + AaluFlatLayout::kMenuBandHeight +
                      AaluFlatLayout::referenceBandHeight(kTitleLineHeight);
  const Geometry g = compute(kHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);

  EXPECT_EQ(g.scale, 100);
  EXPECT_EQ(bandBottom(g), menuTop(kHeight));
  EXPECT_EQ(g.rowHeight, HomeRenderer::kThumbnailCoverHeight + AaluFlatLayout::kThumbTitleGap +
                             AaluFlatLayout::kThumbTitleLines * kTitleLineHeight);
}

TEST(AaluFlatLayout, LandscapeShrinksTheBandInsteadOfRunningUnderTheMenu) {
  const Geometry g = compute(kLandscapeHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);

  EXPECT_TRUE(g.visible);
  EXPECT_LT(g.scale, 100);
  // 480 - 40 (header) - 40 (hints) - 80 (menu band) = 320 px for a 648 px band.
  EXPECT_EQ(g.scale, 320 * 100 / AaluFlatLayout::referenceBandHeight(kTitleLineHeight));
  EXPECT_LT(g.heroHeight, 300);
  EXPECT_LT(g.thumbCoverHeight, HomeRenderer::kThumbnailCoverHeight);
  EXPECT_LE(bandBottom(g), menuTop(kLandscapeHeight));
}

TEST(AaluFlatLayout, BothLandscapeRotationsAndInvertedPortraitKeepTheSameBand) {
  // The renderer reports 800x480 for both landscape rotations and 480x800 for
  // both portrait ones, so the vertical layout cannot depend on the rotation.
  const int heights[] = {kPortraitHeight, kLandscapeHeight, kPortraitHeight, kLandscapeHeight};
  const int widths[] = {kPortraitWidth, kLandscapeWidth, kPortraitWidth, kLandscapeWidth};
  for (int i = 0; i < 4; ++i) {
    const Geometry g = compute(heights[i], kTopPadding, kButtonHintsHeight, kTitleLineHeight);
    EXPECT_LE(bandBottom(g), menuTop(heights[i]))
        << "band overflows for a " << widths[i] << "x" << heights[i] << " panel";
    // The hero keeps its 2:3 cover and stays inside the panel's width.
    EXPECT_EQ(g.heroWidth, g.heroHeight * 2 / 3);
    EXPECT_LE(g.heroPadding + g.heroWidth + g.heroPadding, widths[i]);
  }
}

TEST(AaluFlatLayout, ThumbnailGridIsCentredAndDoesNotOverlap) {
  const Geometry g = compute(kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  const int rowX = AaluFlatLayout::thumbRowX(kPortraitWidth, g.thumbWidth, g.thumbGap);

  // 3 * 137 + 2 * 19 = 449, centred in 480.
  EXPECT_EQ(rowX, 15);

  for (int i = 0; i < AaluFlatLayout::kThumbColumns; ++i) {
    const int x = AaluFlatLayout::thumbTileX(kPortraitWidth, g.thumbWidth, g.thumbGap, i);
    EXPECT_EQ(x, rowX + i * (g.thumbWidth + g.thumbGap));
    EXPECT_LE(x + g.thumbWidth, kPortraitWidth);
    if (i > 0) {
      const int previousRight =
          AaluFlatLayout::thumbTileX(kPortraitWidth, g.thumbWidth, g.thumbGap, i - 1) + g.thumbWidth;
      EXPECT_LT(previousRight, x) << "tiles must not overlap";
    }
  }
}

// MappedInputManager::colTouch()'s hit rule, re-stated here because the manager
// needs a renderer and a live touch device. HomeActivity feeds it exactly these
// numbers (left = first tile's x, step = tile width + gap, colWidth = tile
// width, y range = the row band), so this checks the geometry the home hands
// over, not the manager's own implementation.
int tileAt(const int x, const int y, const int left, const int step, const int count, const int yStart, const int yEnd,
           const int colWidth) {
  if (step <= 0 || count <= 0) return -1;
  if (y < yStart || y >= yEnd || x < left) return -1;
  const int col = (x - left) / step;
  if (col >= count) return -1;
  if (colWidth > 0 && (x - left) % step >= colWidth) return -1;
  return col;
}

TEST(AaluFlatLayout, ThumbnailHitBandsLandOnTheDrawnTiles) {
  const Geometry g = compute(kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  const int left = AaluFlatLayout::thumbTileX(kPortraitWidth, g.thumbWidth, g.thumbGap, 0);
  const int step = g.thumbWidth + g.thumbGap;
  const int y = g.rowY + g.thumbCoverHeight / 2;

  for (int i = 0; i < AaluFlatLayout::kThumbColumns; ++i) {
    const int tileLeft = AaluFlatLayout::thumbTileX(kPortraitWidth, g.thumbWidth, g.thumbGap, i);
    for (const int x : {tileLeft, tileLeft + g.thumbWidth / 2, tileLeft + g.thumbWidth - 1}) {
      EXPECT_EQ(tileAt(x, y, left, step, AaluFlatLayout::kThumbColumns, g.rowY, g.rowY + g.rowHeight, g.thumbWidth), i)
          << "x=" << x;
    }
  }

  // The gap between two tiles is a miss, as is a tap above the row.
  EXPECT_EQ(tileAt(left + g.thumbWidth + g.thumbGap / 2, y, left, step, AaluFlatLayout::kThumbColumns, g.rowY,
                   g.rowY + g.rowHeight, g.thumbWidth),
            -1);
  EXPECT_EQ(
      tileAt(left, g.rowY - 1, left, step, AaluFlatLayout::kThumbColumns, g.rowY, g.rowY + g.rowHeight, g.thumbWidth),
      -1);
}

TEST(AaluFlatLayout, MenuTilesFitTheBandForFourAndFiveEntries) {
  // The band draws whatever the home's menu holds: four destinations, or five
  // when a Plugins/OPDS slot is configured.
  for (const int count : {4, 5}) {
    int previousRight = 0;
    int previousLabelRight = 0;
    for (int i = 0; i < count; ++i) {
      const AaluFlatLayout::MenuTile tile = AaluFlatLayout::menuTile(0, kPortraitWidth, i, count);
      EXPECT_GT(tile.width, 0) << "count=" << count;
      EXPECT_GE(tile.x, AaluFlatLayout::kRuleInset);
      EXPECT_LE(tile.x + tile.width, kPortraitWidth - AaluFlatLayout::kRuleInset);
      if (i > 0) EXPECT_LT(previousRight, tile.x) << "menu tiles must not overlap";
      previousRight = tile.x + tile.width;

      // The label budget is the tile plus the gap either side, centred on the
      // tile: two adjacent labels therefore touch at most, never overlap.
      const int labelBudget = tile.width + AaluFlatLayout::kMenuTileGap;
      const int labelLeft = tile.x + (tile.width - labelBudget) / 2;
      EXPECT_GE(labelLeft, previousLabelRight) << "labels must not overlap";
      previousLabelRight = labelLeft + labelBudget;
    }
  }
}

TEST(AaluFlatLayout, NoRoomLeavesTheBandInvisible) {
  // Less than the menu band plus the top padding: nothing can be drawn.
  const Geometry g =
      compute(kTopPadding + AaluFlatLayout::kMenuBandHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);

  EXPECT_FALSE(g.visible);
  EXPECT_EQ(g.scale, 0);
  EXPECT_EQ(g.heroHeight, 0);
  EXPECT_EQ(g.rowHeight, 0);
}

}  // namespace
