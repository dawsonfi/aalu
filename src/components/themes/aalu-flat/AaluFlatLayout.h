#pragma once

#include "components/HomeRenderer.h"
#include "components/themes/aalu-home/AaluHomeLayout.h"

// Geometry of the AALU Flat home: a hero card, a single row of three cover
// tiles, and the four-tile menu band, arranged over the panel's content area.
//
// Every number is derived here so the theme's drawing and HomeActivity's touch
// bands come from one place, and so the layout can be checked on the host
// without a renderer (test/aalu_flat_layout). The reference numbers are the
// archive's portrait layout; `scalePercent` shrinks the hero and the row
// together on a shorter panel, leaving the menu band and the (unscaled) rule
// positions alone.
namespace AaluFlatLayout {

constexpr int kHeroCoverHeight = 300;  // the hero card is its cover: 200x300 at scale 100
constexpr int kHeroPadding = 20;       // hero cover's left inset, and cover-to-metadata gap
constexpr int kBandGap = 84;           // hero bottom to thumbnail row top; the divider sits in the middle
constexpr int kThumbTitleGap = 6;      // cover to title label
constexpr int kThumbTitleLines = 2;    // title label wraps to at most two lines

// The menu band and the three-column cover grid are AALU's home chrome, shared
// with the Carousel home; their numbers and their split live in AaluHomeLayout
// and are re-exported here, so a caller that reads the flat band, its thumbnail
// row and the menu band it sits above has one header. kRuleInset insets both the
// menu band's rules and the divider between the hero and the thumbnail row, so
// every rule on the screen lines up.
using AaluHomeLayout::kMenuBandHeight;
using AaluHomeLayout::kMenuIconLabelGap;
using AaluHomeLayout::kMenuIconSize;
using AaluHomeLayout::kMenuTileGap;
using AaluHomeLayout::kRuleInset;
using AaluHomeLayout::MenuTile;
using AaluHomeLayout::menuTile;

constexpr int kThumbColumns = AaluHomeLayout::kRowColumns;
constexpr int kThumbWidth = AaluHomeLayout::kRowTileWidth;
constexpr int kThumbGap = AaluHomeLayout::kRowTileGap;

constexpr int thumbRowX(const int contentWidth, const int thumbWidth, const int thumbGap) {
  return AaluHomeLayout::rowX(contentWidth, thumbWidth, thumbGap);
}

constexpr int thumbTileX(const int contentWidth, const int thumbWidth, const int thumbGap, const int index) {
  return AaluHomeLayout::rowTileX(contentWidth, thumbWidth, thumbGap, index);
}

// Hero + divider gap + one thumbnail tile with its wrapped title, at scale 100
// for a title line of `lineHeight`. Of the space above the menu band, this is
// what has to fit.
constexpr int referenceBandHeight(const int lineHeight) {
  return kHeroCoverHeight + kBandGap + HomeRenderer::kThumbnailCoverHeight + kThumbTitleGap +
         kThumbTitleLines * lineHeight;
}

// Percent of the reference size the band can keep inside `contentHeight`.
// 100 on a portrait panel, less when the panel is short (landscape), 0 when
// there is no room for the band at all.
constexpr int scalePercent(int contentHeight, int topPadding, int buttonHintsHeight, int lineHeight) {
  const int available = contentHeight - topPadding - buttonHintsHeight - kMenuBandHeight;
  if (available <= 0) return 0;
  const int pct = available * 100 / referenceBandHeight(lineHeight);
  return pct < 100 ? pct : 100;
}

struct Geometry {
  bool visible = false;  // false when the band does not fit; nothing is drawn or touched
  int scale = 0;         // percent, see scalePercent()
  int originY = 0;       // top of the hero card, relative to the content area's top edge
  int heroHeight = 0;
  int heroWidth = 0;  // cover width; the hero card is the cover plus the metadata column
  int heroPadding = 0;
  int bandGap = 0;
  int thumbWidth = 0;
  int thumbGap = 0;
  int thumbCoverHeight = 0;
  int thumbTitleGap = 0;
  int thumbTitleHeight = 0;
  int rowY = 0;
  int rowHeight = 0;  // cover + title slot
};

inline Geometry compute(const int contentHeight, const int topPadding, const int buttonHintsHeight,
                        const int lineHeight) {
  Geometry g;
  g.scale = scalePercent(contentHeight, topPadding, buttonHintsHeight, lineHeight);
  if (g.scale <= 0) return g;
  const auto scaled = [&g](const int value) { return value * g.scale / 100; };
  g.visible = true;
  g.originY = topPadding;
  g.heroHeight = scaled(kHeroCoverHeight);
  // The hero cover and the thumbnail covers are both 2:3.
  g.heroWidth = g.heroHeight * 2 / 3;
  g.heroPadding = scaled(kHeroPadding);
  g.bandGap = scaled(kBandGap);
  g.thumbWidth = scaled(kThumbWidth);
  g.thumbGap = scaled(kThumbGap);
  g.thumbCoverHeight = scaled(HomeRenderer::kThumbnailCoverHeight);
  g.thumbTitleGap = scaled(kThumbTitleGap);
  g.thumbTitleHeight = scaled(kThumbTitleLines * lineHeight);
  g.rowY = g.originY + g.heroHeight + g.bandGap;
  g.rowHeight = g.thumbCoverHeight + g.thumbTitleGap + g.thumbTitleHeight;
  return g;
}

}  // namespace AaluFlatLayout
