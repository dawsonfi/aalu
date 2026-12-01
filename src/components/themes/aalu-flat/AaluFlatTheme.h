#pragma once

#include "components/themes/aalu/AaluTheme.h"

namespace AaluFlatMetrics {
// AALU's skin unchanged, with four recents loaded: the flat home's hero plus the
// three tiles of its thumbnail row.
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = AaluMetrics::values;
  v.homeRecentBooksCount = 4;
  return v;
}();
}  // namespace AaluFlatMetrics

// AALU's skin, inherited unchanged from AaluTheme.
class AaluFlatTheme : public AaluTheme {};
