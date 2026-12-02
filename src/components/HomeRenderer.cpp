#include "HomeRenderer.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>

#include "fontIds.h"

namespace {

constexpr int kCoverCornerRadius = 6;

// Draws 0..2 "ghost" covers back-up-right of the primary cover so a series
// stack reads as a pile at a glance (a count badge alone makes you read the
// number). Each ghost is drawn before the front cover, which paints over its
// inner edge, so the books look layered. On a 1-bit panel each ghost is a
// white-filled, single-pixel rounded border -- a clean silhouette.
void drawBackStack(const GfxRenderer& renderer, int x, int y, int width, int height, int depth) {
  if (depth <= 0) return;
  if (depth > 2) depth = 2;
  for (int g = depth; g >= 1; --g) {
    const int gx = x + 4 * g;
    const int gy = y - 4 * g;
    renderer.fillRoundedRect(gx, gy, width, height, kCoverCornerRadius, Color::White);
    renderer.drawRoundedRect(gx, gy, width, height, 1, kCoverCornerRadius, true);
  }
}

// Small rounded badge with a book count, anchored to the cover's top-right.
void drawCountBadge(const GfxRenderer& renderer, int coverX, int coverY, int coverW, int count) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "%d", count);
  const int textW = renderer.getTextWidth(SMALL_FONT_ID, buf);
  const int textH = renderer.getLineHeight(SMALL_FONT_ID);
  constexpr int kPadX = 5;
  constexpr int kPadY = 3;
  const int w = textW + 2 * kPadX;
  const int h = textH + 2 * kPadY;
  const int x = coverX + coverW - w - 2;
  const int y = coverY + 4;

  renderer.fillRoundedRect(x, y, w, h, h / 2, Color::Black);
  renderer.drawText(SMALL_FONT_ID, x + kPadX, y + kPadY, buf, /*black=*/false);
}

}  // namespace

namespace HomeRenderer {

std::string coverThumbPath(const std::string& bookPath, int height) {
  if (FsHelpers::hasXtcExtension(bookPath)) return Xtc(bookPath, "/.crosspoint").getThumbBmpPath(height);
  return Epub(bookPath, "/.crosspoint").getThumbBmpPath(height);
}

void drawShelfTile(const GfxRenderer& renderer, int x, int y, int width, int height, const std::string& thumbPath,
                   int stackSize) {
  const int ghostDepth = stackSize > 1 ? std::min(2, stackSize - 1) : 0;
  if (ghostDepth > 0) {
    drawBackStack(renderer, x, y, width, height, ghostDepth);
  }

  if (!thumbPath.empty()) {
    HalFile file;
    if (Storage.openFileForRead("BSH", thumbPath, file)) {
      Bitmap bitmap(file);
      if (bitmap.parseHeaders() == BmpReaderError::Ok) {
        // Thumbs are generated at (0.6 * height) x height; centre them in the
        // tile so a narrower cover doesn't sit flush against the left edge.
        const int bx = x + (width - bitmap.getWidth()) / 2;
        const int by = y + (height - bitmap.getHeight()) / 2;
        renderer.drawBitmap(bitmap, bx, by, bitmap.getWidth(), bitmap.getHeight());
      }
      file.close();
    }
  }

  if (stackSize > 1) {
    drawCountBadge(renderer, x, y, width, stackSize);
  }
}

void drawTileProgressBar(const GfxRenderer& renderer, int coverX, int coverY, int coverW, int coverH, int8_t percent) {
  if (percent < 0) return;
  constexpr int kBarH = 6;
  constexpr int kMargin = 6;
  const int barW = coverW - 2 * kMargin;
  if (barW <= 2 || coverH <= kBarH + kMargin) return;
  const int clamped = percent > 100 ? 100 : percent;
  const int barX = coverX + kMargin;
  const int barY = coverY + coverH - kBarH - kMargin;

  // White backing so the bar stays legible over any cover art, then a plain
  // outlined fill -- the reading-progress idiom, not AALU's haloed pill.
  renderer.fillRect(barX, barY, barW, kBarH, false);
  renderer.drawRect(barX, barY, barW, kBarH, true);
  if (clamped > 0) {
    const int fillW = (barW - 2) * clamped / 100;
    if (fillW > 0) renderer.fillRect(barX + 1, barY + 1, fillW, kBarH - 2, true);
  }
}

}  // namespace HomeRenderer
