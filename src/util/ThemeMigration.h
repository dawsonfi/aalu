#pragma once

#include <cstdint>

// Settings written before this rebase carry AALU's own theme indices, which do
// not all mean the same thing as upstream's. AALU's last live enum was
// CLASSIC=0, LYRA=1, LYRA_3_COVERS=2, RECENT6=3 and it also stored a separate
// `homeStyle` byte (HOME_FLAT=0, HOME_CAROUSEL=1). Upstream's enum is
// CLASSIC=0, LYRA=1, LYRA_3_COVERS=2, ROUNDEDRAFF=3, COVER_GRID=4, and AALU is
// appended as index 5. Index 3 collides: Recent 6 on an AALU device, Rounded
// Raff on an upstream one.
//
// AALU Flat was retired (index 6) and the carousel moved down onto it (was 7),
// so only a stored 7 still needs translating. Index 6 means the carousel to
// every build from here on: a file that holds one cannot be told apart from the
// retired flat home, and reading it back as AALU would undo the picker's own
// write on the next boot.
//
// Everything here is plain arithmetic so the mapping can be tested on the host;
// CrossPointSettings.cpp static_asserts these values against UI_THEME.
namespace legacyTheme {

constexpr uint8_t RECENT6 = 3;
constexpr uint8_t COVER_GRID = 4;
constexpr uint8_t AALU = 5;
constexpr uint8_t AALU_CAROUSEL = 6;
// AALU Flat's old index. The carousel was moved onto that slot, so the two
// names share a value: this one records what a stored 6 used to mean, and
// migrateUiTheme leaves it alone.
constexpr uint8_t AALU_FLAT = AALU_CAROUSEL;
constexpr uint8_t LEGACY_CAROUSEL = 7;  // AALU Carousel's index before the move

// Values 0..2 mean the same theme in both vocabularies, and 4 never existed on
// an AALU device, so both are left alone. A stored 3 is separated by the
// document it came from: AALU's settings.json still carried `opdsServerUrl`
// while it wrote RECENT6, upstream moved its OPDS servers into their own store
// (dropping that key) before Rounded Raff took index 3. Recent 6 has no
// re-ported theme yet, so it lands on the AALU skin.
constexpr uint8_t migrateUiTheme(const uint8_t stored, const bool writtenByAalu) {
  if (stored == RECENT6 && writtenByAalu) return AALU;
  return stored == LEGACY_CAROUSEL ? AALU_CAROUSEL : stored;
}

// AALU's homeStyle chose between its two home layouts, both of which are AALU's
// skin: HOME_FLAT is the AALU theme, HOME_CAROUSEL the carousel.
constexpr uint8_t HOME_FLAT = 0;
constexpr uint8_t migrateHomeStyle(const uint8_t stored) { return stored == HOME_FLAT ? AALU : AALU_CAROUSEL; }

}  // namespace legacyTheme
