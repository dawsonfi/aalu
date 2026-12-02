#include <gtest/gtest.h>

#include <cstdlib>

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

using AaluCarouselLayout::compute;
using AaluCarouselLayout::Geometry;
using AaluCarouselLayout::slotBox;

int flowLeft(const Geometry& g) { return slotBox(g, -2).x; }
int flowRight(const Geometry& g) { return slotBox(g, 2).x + slotBox(g, 2).width; }
int titleBottom(const Geometry& g) { return g.titleY + AaluCarouselLayout::kTitleLines * kTitleLineHeight; }

constexpr int kPanels[][2] = {{kPortraitWidth, kPortraitHeight}, {kLandscapeWidth, kLandscapeHeight}};

TEST(AaluCarouselLayout, PortraitFitsAboveTheMenuBand) {
  const Geometry g = compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  ASSERT_TRUE(g.visible);
  EXPECT_GE(g.centerY, kTopPadding);
  EXPECT_LE(titleBottom(g), AaluCarouselLayout::menuTop(kPortraitHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, LandscapeFitsAboveTheMenuBand) {
  const Geometry g = compute(kLandscapeWidth, kLandscapeHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  ASSERT_TRUE(g.visible);
  EXPECT_LE(titleBottom(g), AaluCarouselLayout::menuTop(kLandscapeHeight, kButtonHintsHeight));
}

TEST(AaluCarouselLayout, FarCoversStayInsideTheContentEdges) {
  for (const auto& panel : kPanels) {
    const Geometry g = compute(panel[0], panel[1], kTopPadding, kButtonHintsHeight, kTitleLineHeight);
    ASSERT_TRUE(g.visible);
    EXPECT_GE(flowLeft(g), AaluCarouselLayout::kFlowMargin - 1);
    EXPECT_LE(flowRight(g), panel[0] - AaluCarouselLayout::kFlowMargin + 1);
  }
}

TEST(AaluCarouselLayout, CentreCoverIsHorizontallyCentred) {
  const Geometry g = compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  ASSERT_TRUE(g.visible);
  EXPECT_LE(std::abs(g.centerX * 2 + g.centerWidth - kPortraitWidth), 1);
}

TEST(AaluCarouselLayout, KeystoneRisesTowardTheOuterEdge) {
  const Geometry g = compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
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
  const Geometry g = compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  ASSERT_TRUE(g.visible);
  EXPECT_EQ(slotBox(g, -1).x, g.centerX - g.sideWidth + g.nearOverlap);
  EXPECT_EQ(slotBox(g, 1).x, g.centerX + g.centerWidth - g.nearOverlap);
  EXPECT_EQ(slotBox(g, -2).x, slotBox(g, -1).x - g.farStep);
  EXPECT_EQ(slotBox(g, 2).x, slotBox(g, 1).x + g.farStep);
}

TEST(AaluCarouselLayout, SideSlotsShareTheCentresVerticalBand) {
  const Geometry g = compute(kPortraitWidth, kPortraitHeight, kTopPadding, kButtonHintsHeight, kTitleLineHeight);
  ASSERT_TRUE(g.visible);
  for (const int offset : {-2, -1, 1, 2}) {
    const auto box = slotBox(g, offset);
    EXPECT_GE(box.y, g.centerY);
    EXPECT_LE(box.y + box.height, g.centerY + g.centerHeight);
  }
}

TEST(AaluCarouselLayout, NoRoomLeavesTheBandInvisible) {
  const int tiny = kTopPadding + kButtonHintsHeight + AaluHomeLayout::kMenuBandHeight + 40;
  EXPECT_FALSE(compute(kPortraitWidth, tiny, kTopPadding, kButtonHintsHeight, kTitleLineHeight).visible);
}

}  // namespace
