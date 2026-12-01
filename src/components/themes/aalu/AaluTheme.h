#pragma once

#include "components/themes/BaseTheme.h"

class GfxRenderer;

// AALU skin metrics (zero runtime cost).
//
// The spacing numbers are AALU's own, from the LyraMetrics of its single
// pre-rebase skin. The shape fields upstream added after the fork (list radii
// and insets, header rule and alignment, popup / sheet / control geometry) keep
// upstream Lyra's values: that rounded pill look is the skin AALU shipped.
// The home slot and the menu rows stay upstream Classic's, because this theme
// draws Classic's home layout and its cover card sizes its thumbnail from
// Classic's homeCoverHeight.
namespace AaluMetrics {
constexpr ThemeMetrics values = {.batteryWidth = 28,
                                 .batteryHeight = 14,
                                 .topPadding = 5,
                                 .batteryBarHeight = 40,
                                 .headerHeight = 84,
                                 .verticalSpacing = 16,
                                 .previewPadding = 12,
                                 .previewHeightPercent = 30,
                                 .contentSidePadding = 20,
                                 .listRowHeight = 40,
                                 .listWithSubtitleRowHeight = 60,
                                 .listRowGap = 0,
                                 .listRowRadius = 6,
                                 .listInset = 20,
                                 .listSidePadding = 8,
                                 .listSelectionStyle = 1,  // light pill
                                 .listScrollWidth = 4,
                                 .listScrollSide = 0,
                                 .listTitleBold = false,
                                 .headerSidePadding = 18,
                                 .headerUnderlineSize = 3,
                                 .headerTitleAlign = 0,  // left
                                 .headerBatterySide = 0,
                                 .headerClockCentered = false,
                                 .menuRowHeight = BaseMetrics::values.menuRowHeight,
                                 .menuSpacing = BaseMetrics::values.menuSpacing,
                                 .tabSpacing = 8,
                                 .tabBarHeight = 40,
                                 .scrollBarWidth = 4,
                                 .scrollBarRightOffset = 5,
                                 .homeTopPadding = BaseMetrics::values.homeTopPadding,
                                 .homeCoverHeight = BaseMetrics::values.homeCoverHeight,
                                 .homeCoverTileHeight = BaseMetrics::values.homeCoverTileHeight,
                                 .homeRecentBooksCount = BaseMetrics::values.homeRecentBooksCount,
                                 .homeContinueReadingInMenu = BaseMetrics::values.homeContinueReadingInMenu,
                                 .homeMenuTopOffset = BaseMetrics::values.homeMenuTopOffset,
                                 .buttonHintsHeight = 40,
                                 .sideButtonHintsWidth = 30,
                                 .progressBarHeight = 16,
                                 .progressBarMarginTop = 1,
                                 .statusBarHorizontalMargin = 5,
                                 .statusBarVerticalMargin = 19,
                                 .keyboardKeyHeight = 50,
                                 .keyboardKeySpacing = 0,
                                 .keyboardCenteredText = true,
                                 .keyboardVerticalOffset = -13,
                                 .keyboardTextFieldWidthPercent = 85,
                                 .keyboardWidthPercent = 94,
                                 .popupTopOffsetRatio = 0.165f,
                                 .popupMarginX = 16,
                                 .popupMarginY = 12,
                                 .popupFrameThickness = 2,
                                 .popupCornerRadius = 6,
                                 .popupTextBold = false,
                                 .popupTextInverted = false,
                                 .popupTextBaselineOffsetY = -2,
                                 .popupProgressBarHeight = 4,
                                 .popupProgressDrawOutline = false,
                                 .popupProgressClampPercent = false,
                                 .popupProgressFillInverted = false,
                                 .popupProgressOutlineInverted = false,
                                 .optionPopupItemSpacing = 8,
                                 .optionPopupInnerPadding = 20,
                                 .optionPopupSelectionVPadding = 12,
                                 .optionPopupDialogSideMargin = 20,
                                 .textFieldHorizontalPadding = 6,
                                 .textFieldNormalThickness = 1,
                                 .textFieldCursorThickness = 3,
                                 .textFieldLineEndOffset = 0,
                                 .controlRadius = 6,
                                 .sheetRadius = 6,
                                 .capsuleRadius = 6};
}  // namespace AaluMetrics

// The AALU skin over upstream's Classic home layout: rounded hint pills, a
// left-aligned header with a bottom rule and small-label sub-headers. F3 and F4
// derive from this and override the home drawing only.
class AaluTheme : public BaseTheme {
 public:
  void drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                     const char* rightLabel = nullptr) const override;
  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                       const char* btn4) const override;
  void drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const override;
  bool showsFileIcons() const override { return true; }
};
