#pragma once

#include "components/HomeRenderer.h"
#include "components/themes/aalu-home/AaluHomeLayout.h"

// Geometry of the AALU Carousel home: a five-cover flow whose centre cover is
// full size and whose two near and two far covers are keystoned down at their
// inner edge, with the selected book's title beneath the flow and, below that,
// either the selected book's description or the row of further recents. The
// panel's bottom carries the shared horizontal menu band (AaluHomeLayout).
//
// Every number is derived here so the theme's drawing and HomeActivity's touch
// bands come from one place, and so the layout can be checked on the host
// without a renderer (test/aalu_carousel_layout).
namespace AaluCarouselLayout {

constexpr int kVisibleCovers = 5;
constexpr int kTopGap = 16;       // content top to the flow's top
constexpr int kTitleGapTop = 12;  // centre cover bottom to the title baseline
constexpr int kTitleLines = 2;    // the title wraps to at most two lines
constexpr int kBottomGap = 10;    // title bottom to the menu band's rule
constexpr int kTitleSidePadding = 20;
constexpr int kMinCoverHeight = 60;

// The row of further recents below the title: the recents the flow does not
// show, up to a row of three, on the home's shared three-column grid
// (AaluHomeLayout). It fills the band the flow's width-capped cover leaves
// unused; it is absent when the flow already shows every recent, when the
// selected book's description takes the band instead, or when no cover of at
// least kMinRowCoverHeight fits beneath the title.
constexpr int kRowSlots = AaluHomeLayout::kRowColumns;
constexpr int kRowGapTop = 10;     // title bottom to the row's top
constexpr int kRowTitleGap = 6;    // cover to title label
constexpr int kRowTitleLines = 2;  // title label wraps to at most two lines
constexpr int kMinRowCoverHeight = 48;

// The band's other tenant: the selected book's description, in the small font,
// left-aligned on the title's side padding. It needs this many lines of room to
// be worth taking the band from the row.
constexpr int kMinDescriptionLines = 2;

// Cover thumbnails are generated 0.6 * height wide, so the centre slot takes the
// same aspect and the thumbnail fills it exactly.
constexpr int kCoverAspectPctW = 60;

// Side covers: 30% of the centre cover's width, 90% of its height at the outer
// edge falling to 80% at the inner edge, tucked 15% of their width under the
// centre cover, the far slot another 75% of a side width past its near slot.
constexpr int kSideWidthPctOfCenter = 30;
constexpr int kSideInnerPct = 90;
constexpr int kSideOuterPct = 80;
constexpr int kSideOverlapPct = 15;
constexpr int kSideFarStepPct = 75;
constexpr int kSlotFrame = 2;  // side slot bbox grows by this to hold the keystone outline

// The five slots must fit the content width: the flow is (1 + 2 * 0.48) = 1.96
// centre widths wide, so a wider centre cover pushes the far slots off the edge.
constexpr int kFlowWidthPermille = 1960;
constexpr int kFlowMargin = 8;  // keep the far covers this far inside the content edges

struct Geometry {
  bool visible = false;  // false when the flow and its title do not fit above the menu band
  int centerX = 0;       // all coordinates are relative to the content area's top-left
  int centerY = 0;
  int centerWidth = 0;
  int centerHeight = 0;
  int sideWidth = 0;
  int sideBoxY = 0;  // top of a side slot's bbox (tallest keystone column, centred on the flow)
  int sideBoxHeight = 0;
  int innerHeight = 0;  // near slot's inner edge height
  int outerHeight = 0;  // near slot's outer edge height
  int nearOverlap = 0;  // how far a near slot tucks under the centre cover
  int farStep = 0;      // far slot's extra offset past its near slot
  int titleY = 0;
  int titleWidth = 0;
  bool rowVisible = false;  // false when the flow shows every recent, or no row fits
  int rowY = 0;
  int rowCoverHeight = 0;
  int rowCoverWidth = 0;
  int rowHeight = 0;  // cover + title gap + title lines
  // The description, when the selected book has one: it takes the band in the
  // row's place, so the two are never both visible.
  bool descriptionVisible = false;
  int descriptionY = 0;
  int descriptionHeight = 0;
  int descriptionWidth = 0;
};

// Top of the menu band, relative to the content area, on a panel whose content
// is `contentHeight` tall above `buttonHintsHeight` of button hints.
inline int menuTop(const int contentHeight, const int buttonHintsHeight) {
  return contentHeight - buttonHintsHeight - AaluHomeLayout::kMenuBandHeight;
}

// `recentCount` is the raw recents the home loaded: the row is absent when the
// flow already shows them all (kVisibleCovers or fewer). `hasDescription` says
// whether the selected book has a description to put in the row's band instead.
// `rowLineHeight` is the small font's line height, so the row's title slot and
// the description's lines are measured from the font, not from a guess.
inline Geometry compute(const int contentWidth, const int contentHeight, const int topPadding,
                        const int buttonHintsHeight, const int titleLineHeight, const int rowLineHeight,
                        const int recentCount, const bool hasDescription) {
  Geometry g;
  if (contentWidth <= 2 * kFlowMargin) return g;
  const int coverTop = topPadding + kTopGap;
  const int available =
      menuTop(contentHeight, buttonHintsHeight) - coverTop - kBottomGap - kTitleGapTop - kTitleLines * titleLineHeight;
  if (available < kMinCoverHeight) return g;

  const int widthCap = (contentWidth - 2 * kFlowMargin) * 1000 / kFlowWidthPermille;
  if (widthCap <= 0) return g;

  int coverHeight = available < widthCap * 100 / kCoverAspectPctW ? available : widthCap * 100 / kCoverAspectPctW;
  if (coverHeight < kMinCoverHeight) coverHeight = kMinCoverHeight;
  int coverWidth = coverHeight * kCoverAspectPctW / 100;
  if (coverWidth > widthCap) {
    coverWidth = widthCap;
    coverHeight = coverWidth * 100 / kCoverAspectPctW;
  }

  g.visible = true;
  g.centerWidth = coverWidth;
  g.centerHeight = coverHeight;
  g.centerX = (contentWidth - coverWidth) / 2;
  g.centerY = coverTop;
  const int sidePct = coverWidth * kSideWidthPctOfCenter / 100;
  g.sideWidth = sidePct > 24 ? sidePct : 24;
  g.innerHeight = coverHeight * kSideInnerPct / 100;
  g.outerHeight = coverHeight * kSideOuterPct / 100;
  g.sideBoxHeight = g.innerHeight + kSlotFrame;
  g.sideBoxY = g.centerY + coverHeight / 2 - g.innerHeight / 2;
  g.nearOverlap = g.sideWidth * kSideOverlapPct / 100;
  g.farStep = g.sideWidth * kSideFarStepPct / 100;
  g.titleY = g.centerY + coverHeight + kTitleGapTop;
  g.titleWidth = contentWidth - 2 * kTitleSidePadding;

  // The band below the title holds one thing: the selected book's description
  // when it has one, otherwise the row of further recents. Either runs from the
  // row gap under the title down to a kBottomGap above the menu band, so the
  // row's cover shrinks to the room there and the description is clipped to it.
  const int freeHeight = menuTop(contentHeight, buttonHintsHeight) - (g.titleY + kTitleLines * titleLineHeight);
  const int bandHeight = freeHeight - kRowGapTop - kBottomGap;
  g.descriptionVisible = hasDescription && bandHeight >= kMinDescriptionLines * rowLineHeight;
  if (g.descriptionVisible) {
    g.descriptionY = g.titleY + kTitleLines * titleLineHeight + kRowGapTop;
    g.descriptionHeight = bandHeight;
    g.descriptionWidth = g.titleWidth;
  } else {
    const int rowCover = bandHeight - kRowTitleGap - kRowTitleLines * rowLineHeight;
    if (recentCount > kVisibleCovers && rowCover >= kMinRowCoverHeight) {
      const int cover = rowCover < HomeRenderer::kThumbnailCoverHeight ? rowCover : HomeRenderer::kThumbnailCoverHeight;
      g.rowVisible = true;
      g.rowCoverHeight = cover;
      g.rowCoverWidth = cover * kCoverAspectPctW / 100;
      g.rowHeight = cover + kRowTitleGap + kRowTitleLines * rowLineHeight;
      g.rowY = g.titleY + kTitleLines * titleLineHeight + kRowGapTop;
    }
  }
  return g;
}

// Left edge of row tile `index` relative to the content area, on the shared
// three-column grid.
inline int rowTileX(const int contentWidth, const int index) {
  return AaluHomeLayout::rowTileX(contentWidth, AaluHomeLayout::kRowTileWidth, AaluHomeLayout::kRowTileGap, index);
}

// One slot of the flow. `offset` is the distance from the centre cover, in the
// order the flow reads: -2 and -1 are left, +1 and +2 are right, 0 the centre.
// hL/hR are the keystone heights of the box's left and right edges.
struct SlotBox {
  int x;
  int y;
  int width;
  int height;
  int hL;
  int hR;
};

inline SlotBox slotBox(const Geometry& g, const int offset) {
  if (offset == 0) {
    return SlotBox{g.centerX, g.centerY, g.centerWidth, g.centerHeight, g.centerHeight, g.centerHeight};
  }
  const bool left = offset < 0;
  const int nearX = left ? g.centerX - g.sideWidth + g.nearOverlap : g.centerX + g.centerWidth - g.nearOverlap;
  const int x = offset <= -2 ? nearX - g.farStep : (offset >= 2 ? nearX + g.farStep : nearX);
  // The left covers rise toward their outer edge, the right covers toward
  // theirs, so the flow reads as one hill with the centre cover on top.
  return SlotBox{x,
                 g.sideBoxY,
                 g.sideWidth,
                 g.sideBoxHeight,
                 left ? g.innerHeight : g.outerHeight,
                 left ? g.outerHeight : g.innerHeight};
}

}  // namespace AaluCarouselLayout
