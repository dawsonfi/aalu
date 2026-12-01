#include "AaluTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>

#include <algorithm>

#include "fontIds.h"

namespace {
constexpr int hintCornerRadius = 6;
constexpr int subHeaderLabelGap = 8;
constexpr int topSideHintButtonY = 345;
}  // namespace

// AALU's sub-headers use the small label font and a rule across the whole band,
// unlike the Classic header.
void AaluTheme::drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                              const char* rightLabel) const {
  const int contentWidth = std::max(0, rect.width - AaluMetrics::values.contentSidePadding * 2);

  int labelWidth = contentWidth;
  if (rightLabel != nullptr) {
    auto truncatedRightLabel = renderer.truncatedText(SMALL_FONT_ID, rightLabel, contentWidth, EpdFontFamily::REGULAR);
    const int rightLabelWidth = renderer.getTextWidth(SMALL_FONT_ID, truncatedRightLabel.c_str());
    renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - AaluMetrics::values.contentSidePadding - rightLabelWidth,
                      rect.y + 7, truncatedRightLabel.c_str());
    labelWidth = std::max(0, contentWidth - rightLabelWidth - subHeaderLabelGap);
  }

  if (labelWidth > 0) {
    auto truncatedLabel = renderer.truncatedText(UI_10_FONT_ID, label, labelWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, rect.x + AaluMetrics::values.contentSidePadding, rect.y + 6,
                      truncatedLabel.c_str(), true, EpdFontFamily::REGULAR);
  }

  renderer.drawLine(rect.x, rect.y + rect.height - 1, rect.x + rect.width - 1, rect.y + rect.height - 1, true);
}

// AALU draws the four front-button hints as rounded pills in fixed slots, with a
// short pill standing in for a button that has no label.
void AaluTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                const char* btn4) const {
  if (gpio.hasTouch()) {
    return;
  }

  const GfxRenderer::Orientation origOrientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  const int pageHeight = renderer.getScreenHeight();
  constexpr int buttonWidth = 80;
  constexpr int smallButtonHeight = 15;
  const int buttonHeight = AaluMetrics::values.buttonHintsHeight;
  const int buttonY = AaluMetrics::values.buttonHintsHeight;  // distance from the bottom edge
  // Keyed to the portrait panel width: the 528-wide X3 gets more spacing than
  // the 480-wide boards (X4, X4 Pro, and the other 800x480 panels).
  constexpr int narrowButtonPositions[] = {58, 146, 254, 342};
  constexpr int wideButtonPositions[] = {65, 157, 291, 383};
  const int* buttonPositions = renderer.getScreenWidth() >= 528 ? wideButtonPositions : narrowButtonPositions;
  const char* labels[] = {btn1, btn2, btn3, btn4};
  const bool grayscale = renderer.getRenderMode() != GfxRenderer::BW && !renderer.grayPlanesAreAbsolute();

  for (int i = 0; i < 4; i++) {
    const int x = buttonPositions[i];
    if (labels[i] != nullptr && labels[i][0] != '\0') {
      renderer.fillRoundedRect(x, pageHeight - buttonY, buttonWidth, buttonHeight, hintCornerRadius,
                               grayscale ? Color::Black : Color::White);
      if (grayscale) continue;
      renderer.drawRoundedRect(x, pageHeight - buttonY, buttonWidth, buttonHeight, 1, hintCornerRadius, true, true,
                               false, false, true);
      drawHintLabel(renderer, SMALL_FONT_ID, labels[i], x, buttonWidth, pageHeight - buttonY, buttonHeight);
    } else {
      renderer.fillRoundedRect(x, pageHeight - smallButtonHeight, buttonWidth, smallButtonHeight, hintCornerRadius,
                               grayscale ? Color::Black : Color::White);
      if (grayscale) continue;
      renderer.drawRoundedRect(x, pageHeight - smallButtonHeight, buttonWidth, smallButtonHeight, 1, hintCornerRadius,
                               true, true, false, false, true);
    }
  }

  renderer.setOrientation(origOrientation);
}

void AaluTheme::drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const {
  if (gpio.hasTouch()) {
    return;
  }

  const int screenWidth = renderer.getScreenWidth();
  constexpr int buttonHeight = 78;

  if (gpio.hasEdgeSideButtons()) {
    // Edge-button layout (X3, X4 Pro): Up on the left, Down on the right.
    constexpr int edgeButtonY = 155;
    constexpr int buttonMargin = 0;

    if (topBtn != nullptr && topBtn[0] != '\0') {
      renderer.drawRoundedRect(buttonMargin, edgeButtonY, AaluMetrics::values.sideButtonHintsWidth, buttonHeight, 1,
                               hintCornerRadius, false, true, false, true, true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, topBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, buttonMargin, edgeButtonY + (buttonHeight + textWidth) / 2, topBtn);
    }

    if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
      const int rightX = screenWidth - AaluMetrics::values.sideButtonHintsWidth;
      renderer.drawRoundedRect(rightX, edgeButtonY, AaluMetrics::values.sideButtonHintsWidth, buttonHeight, 1,
                               hintCornerRadius, true, false, true, false, true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, bottomBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, rightX, edgeButtonY + (buttonHeight + textWidth) / 2, bottomBtn);
    }
    return;
  }

  // X4 layout: both hints stacked on the right edge.
  const char* labels[] = {topBtn, bottomBtn};
  const int x = screenWidth - AaluMetrics::values.sideButtonHintsWidth;

  if (topBtn != nullptr && topBtn[0] != '\0') {
    renderer.drawRoundedRect(x, topSideHintButtonY, AaluMetrics::values.sideButtonHintsWidth, buttonHeight, 1,
                             hintCornerRadius, true, false, true, false, true);
  }

  if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
    renderer.drawRoundedRect(x, topSideHintButtonY + buttonHeight + 5, AaluMetrics::values.sideButtonHintsWidth,
                             buttonHeight, 1, hintCornerRadius, true, false, true, false, true);
  }

  for (int i = 0; i < 2; i++) {
    if (labels[i] != nullptr && labels[i][0] != '\0') {
      const int y = topSideHintButtonY + (i * buttonHeight) + 5;
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, labels[i]);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, x, y + (buttonHeight + textWidth) / 2, labels[i]);
    }
  }
}
