#include <gtest/gtest.h>

#include <cstdlib>

#include "lib/EpdFont/builtinFonts/ubuntu_10_regular.h"
#include "lib/EpdFont/builtinFonts/ubuntu_12_regular.h"
#include "src/components/themes/aalu-carousel/AaluCarouselLayout.h"
#include "src/components/themes/aalu-home/AaluHomeLayout.h"

// The carousel's flow has to fit above the shared menu band on every panel the
// UI runs on, with its two far covers inside the content edges: the home screen
// only draws in Portrait (upstream applies the reading orientation in the
// reader), so the landscape numbers are checked here rather than on a
// screenshot.
namespace {

constexpr int kPortraitWidth = 480;
constexpr int kPortraitHeight = 800;
constexpr int kLandscapeWidth = 800;
constexpr int kLandscapeHeight = 480;
// AaluCarouselMetrics inherits AaluMetrics' chrome.
constexpr int kTopPadding = 40;
constexpr int kButtonHintsHeight = 40;
// The theme derives the title slot from renderer.getLineHeight(UI_12_FONT_ID);
// UI_12_FONT_ID is the built-in ubuntu_12, whose advanceY is that line height.
const int kTitleLineHeight = ubuntu_12_regular.advanceY;
// The row's title is the small font, as on the flat home's row.
const int kRowLineHeight = ubuntu_10_regular.advanceY;
// Enough recents that the flow (five) and the row (three) are both full.
constexpr int kRecents = AaluCarouselLayout::kVisibleCovers + AaluCarouselLayout::kRowSlots;

using AaluCarouselLayout::compute;
using AaluCarouselLayout::Geometry;
using AaluCarouselLayout::slotBox;

int flowLeft(const Geometry& g) { return slotBox(g, -2).x; }
int flowRight(const Geometry& g) { return slotBox(g, 2).x + slotBox(g, 2).width; }
int titleBottom(const Geometry& g) { return g.titleY + AaluCarouselLayout::kTitleLines * kTitleLineHeight; }
int rowBottom(const Geometry& g) { return g.rowY + g.rowHeight; }

Geometry portrait(const int recentCount, const bool hasDescription = false) {
  return compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight, kRowLineHeight,
                 recentCount, hasDescription);
}

constexpr int kPanels[][2] = {{kPortraitWidth, kPortraitHeight}, {kLandscapeWidth, kLandscapeHeight}};

TEST(AaluCarouselLayout, PortraitFitsAboveTheMenuBand) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  EXPECT_GE(g.centerY, kTopPadding);
  EXPECT_LE(titleBottom(g), AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, LandscapeFitsAboveTheMenuBand) {
  const Geometry g = compute(kLandscapeWidth, kLandscapeHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight,
                             kRowLineHeight, kRecents, false);
  ASSERT_TRUE(g.visible);
  EXPECT_LE(titleBottom(g), AaluCarouselLayout::menuTop(kLandscapeHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, FarCoversStayInsideTheContentEdges) {
  for (const auto& panel : kPanels) {
    const Geometry g =
        compute(panel[0], panel[1], kTopPadding, kButtonHintsHeight, kTitleLineHeight, kRowLineHeight, kRecents, false);
    ASSERT_TRUE(g.visible);
    EXPECT_GE(flowLeft(g), AaluCarouselLayout::kFlowMargin - 1);
    EXPECT_LE(flowRight(g), panel[0] - AaluCarouselLayout::kFlowMargin + 1);
  }
}

TEST(AaluCarouselLayout, CentreCoverIsHorizontallyCentred) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  EXPECT_LE(std::abs(g.centerX * 2 + g.centerWidth - kPortraitWidth), 1);
}

TEST(AaluCarouselLayout, KeystoneRisesTowardTheOuterEdge) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  const auto leftNear = slotBox(g, -1);
  const auto rightNear = slotBox(g, 1);
  EXPECT_EQ(leftNear.hL, g.innerHeight);
  EXPECT_EQ(leftNear.hR, g.outerHeight);
  EXPECT_EQ(rightNear.hL, g.outerHeight);
  EXPECT_EQ(rightNear.hR, g.innerHeight);
  EXPECT_LT(leftNear.hR, leftNear.hL);
  EXPECT_LT(g.outerHeight, g.innerHeight);
  EXPECT_LT(g.innerHeight, g.centerHeight);
}

TEST(AaluCarouselLayout, NearSlotsTuckUnderTheCentreAndFarOnesStepPastThem) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  EXPECT_EQ(slotBox(g, -1).x, g.centerX - g.sideWidth + g.nearOverlap);
  EXPECT_EQ(slotBox(g, 1).x, g.centerX + g.centerWidth - g.nearOverlap);
  EXPECT_EQ(slotBox(g, -2).x, slotBox(g, -1).x - g.farStep);
  EXPECT_EQ(slotBox(g, 2).x, slotBox(g, 1).x + g.farStep);
}

TEST(AaluCarouselLayout, LeftwardSwipeAdvancesTheFlow) {
  // The touch home walks the flow with an arrow-key step: a leftward drag brings
  // the next cover in from the right, which is the side the flow paints +1 on.
  EXPECT_EQ(AaluHomeLayout::rowSwipeStep(-1), 1);
  EXPECT_EQ(AaluHomeLayout::rowSwipeStep(+1), -1);
  EXPECT_EQ(AaluHomeLayout::rowSwipeStep(0), 0);
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  EXPECT_GT(slotBox(g, 1).x, slotBox(g, 0).x);
}

TEST(AaluCarouselLayout, SideSlotsShareTheCentresVerticalBand) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  for (const int offset : {-2, -1, 1, 2}) {
    const auto box = slotBox(g, offset);
    EXPECT_GE(box.y, g.centerY);
    EXPECT_LE(box.y + box.height, g.centerY + g.centerHeight);
  }
}

TEST(AaluCarouselLayout, NoRoomLeavesTheBandInvisible) {
  const int tiny = kTopPadding + kButtonHintsHeight + AaluHomeLayout::kMenuBandHeight + 40;
  EXPECT_FALSE(
      compute(kPortraitWidth, tiny, kTopPadding, kButtonHintsHeight, kTitleLineHeight, kRowLineHeight, kRecents, false)
          .visible);
}

TEST(AaluCarouselLayout, RowSitsBelowTheTitleAndAboveTheMenuBand) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.visible);
  ASSERT_TRUE(g.rowVisible);
  EXPECT_GE(g.rowY, titleBottom(g));
  EXPECT_LE(rowBottom(g), AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight));
  // The cover keeps the shelf's 2:3 and the title slot is the font's own line.
  EXPECT_EQ(g.rowCoverWidth, g.rowCoverHeight * AaluCarouselLayout::kCoverAspectPctW / 100);
  EXPECT_EQ(g.rowHeight,
            g.rowCoverHeight + AaluCarouselLayout::kRowTitleGap + AaluCarouselLayout::kRowTitleLines * kRowLineHeight);
}

TEST(AaluCarouselLayout, FlowKeepsItsSizeWhetherOrNotTheRowIsPresent) {
  const Geometry without = portrait(AaluCarouselLayout::kVisibleCovers);
  const Geometry with = portrait(kRecents);
  ASSERT_TRUE(without.visible);
  ASSERT_TRUE(with.visible);
  // Adding the row must not resize the covers: the row takes the band the
  // width-capped centre cover leaves, not the cover's height.
  EXPECT_EQ(with.centerWidth, without.centerWidth);
  EXPECT_EQ(with.centerHeight, without.centerHeight);
  EXPECT_EQ(with.sideWidth, without.sideWidth);
}

TEST(AaluCarouselLayout, RowIsHiddenWhenTheFlowShowsEveryRecent) {
  for (const int recents : {0, 1, AaluCarouselLayout::kVisibleCovers}) {
    const Geometry g = portrait(recents);
    ASSERT_TRUE(g.visible) << "recents=" << recents;
    EXPECT_FALSE(g.rowVisible) << "recents=" << recents;
    EXPECT_EQ(g.rowHeight, 0) << "recents=" << recents;
  }
}

TEST(AaluCarouselLayout, RowGridIsCentredAndDoesNotOverlap) {
  const Geometry g = portrait(kRecents);
  ASSERT_TRUE(g.rowVisible);
  const int rowX = AaluHomeLayout::rowX(kPortraitWidth, AaluHomeLayout::kRowTileWidth, AaluHomeLayout::kRowTileGap);

  for (int i = 0; i < AaluCarouselLayout::kRowSlots; ++i) {
    const int x = AaluCarouselLayout::rowTileX(kPortraitWidth, i);
    EXPECT_EQ(x, rowX + i * (AaluHomeLayout::kRowTileWidth + AaluHomeLayout::kRowTileGap));
    EXPECT_GE(x, 0);
    EXPECT_LE(x + AaluHomeLayout::kRowTileWidth, kPortraitWidth);
    if (i > 0) {
      EXPECT_LT(AaluCarouselLayout::rowTileX(kPortraitWidth, i - 1) + AaluHomeLayout::kRowTileWidth, x)
          << "row tiles must not overlap";
    }
  }
}

// The selected book's description and the row of further recents share the band
// below the title: the description takes it whenever the book has one that fits,
// and the row keeps it otherwise.
TEST(AaluCarouselLayout, DescriptionTakesTheBandFromTheRow) {
  const Geometry g = portrait(kRecents, true);
  ASSERT_TRUE(g.visible);
  ASSERT_TRUE(g.descriptionVisible);
  EXPECT_FALSE(g.rowVisible);
  EXPECT_GE(g.descriptionY, titleBottom(g));
  EXPECT_EQ(g.descriptionY, titleBottom(g) + AaluCarouselLayout::kRowGapTop);
  EXPECT_EQ(g.descriptionY + g.descriptionHeight,
            AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight) - AaluCarouselLayout::kBottomGap);
  EXPECT_EQ(g.descriptionWidth, kPortraitWidth - 2 * AaluCarouselLayout::kTitleSidePadding);
  EXPECT_GE(g.descriptionHeight, AaluCarouselLayout::kMinDescriptionLines * kRowLineHeight);
}

TEST(AaluCarouselLayout, DescriptionFillsTheBandEvenWhenTheFlowShowsEveryRecent) {
  const Geometry g = portrait(AaluCarouselLayout::kVisibleCovers, true);
  ASSERT_TRUE(g.visible);
  ASSERT_TRUE(g.descriptionVisible);
  EXPECT_FALSE(g.rowVisible);
  EXPECT_LE(g.descriptionY + g.descriptionHeight, AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, DescriptionAbsentLeavesTheRowTheBand) {
  const Geometry g = portrait(kRecents, false);
  ASSERT_TRUE(g.visible);
  EXPECT_FALSE(g.descriptionVisible);
  EXPECT_EQ(g.descriptionHeight, 0);
  EXPECT_TRUE(g.rowVisible);
  EXPECT_LE(rowBottom(g), AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, TheFlowStaysWhereItIsWithOrWithoutADescription) {
  const Geometry with = portrait(kRecents, true);
  const Geometry without = portrait(kRecents, false);
  ASSERT_TRUE(with.visible);
  ASSERT_TRUE(without.visible);
  EXPECT_EQ(with.centerY, without.centerY);
  EXPECT_EQ(with.centerHeight, without.centerHeight);
  EXPECT_EQ(with.centerWidth, without.centerWidth);
  EXPECT_EQ(with.titleY, without.titleY);
}

TEST(AaluCarouselLayout, NoRoomLeavesTheDescriptionHidden) {
  // Landscape has no band left under the title at all, so the description must
  // not claim space it cannot show.
  const Geometry g = compute(kLandscapeWidth, kLandscapeHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight,
                             kRowLineHeight, kRecents, true);
  ASSERT_TRUE(g.visible);
  EXPECT_FALSE(g.descriptionVisible);
  EXPECT_EQ(g.descriptionHeight, 0);
}

}  // namespace
