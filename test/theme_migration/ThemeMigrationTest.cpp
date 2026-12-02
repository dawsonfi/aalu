#include <gtest/gtest.h>

#include "src/util/ThemeMigration.h"

// The stored values below are the ones AALU and upstream actually wrote. The
// helper's indices are checked against UI_THEME by static_assert in
// CrossPointSettings.cpp, which a host test cannot include.
TEST(ThemeMigration, UpstreamThemeIndicesKeepTheirMeaning) {
  constexpr uint8_t CLASSIC = 0;
  constexpr uint8_t LYRA = 1;
  constexpr uint8_t LYRA_3_COVERS = 2;
  constexpr uint8_t ROUNDEDRAFF = 3;
  constexpr uint8_t COVER_GRID = 4;

  for (const uint8_t stored : {CLASSIC, LYRA, LYRA_3_COVERS, ROUNDEDRAFF, COVER_GRID}) {
    EXPECT_EQ(legacyTheme::migrateUiTheme(stored, /*writtenByAalu=*/false), stored);
  }
}

TEST(ThemeMigration, CurrentAaluThemesKeepTheirStoredIndex) {
  // AALU and AALU Carousel sit above every legacy index, so a settings file
  // that already names one is left alone.
  for (const uint8_t stored : {legacyTheme::AALU, legacyTheme::AALU_CAROUSEL}) {
    for (const bool writtenByAalu : {false, true}) {
      EXPECT_EQ(legacyTheme::migrateUiTheme(stored, writtenByAalu), stored);
    }
  }
}

TEST(ThemeMigration, RetiredAaluFlatIndexIsLeftAlone) {
  // Index 6 was AALU Flat; the carousel was moved down onto it, so a stored 6
  // is a carousel file and must not be read back as AALU — the picker writes 6
  // for the carousel, and remapping it here would undo that on the next boot.
  constexpr uint8_t STORED_AALU_FLAT = legacyTheme::AALU_FLAT;
  EXPECT_EQ(STORED_AALU_FLAT, legacyTheme::AALU_CAROUSEL);
  for (const bool writtenByAalu : {false, true}) {
    EXPECT_EQ(legacyTheme::migrateUiTheme(STORED_AALU_FLAT, writtenByAalu), legacyTheme::AALU_CAROUSEL);
  }
}

TEST(ThemeMigration, StoredSevenIsTheCarousel) {
  // 7 was the carousel's index before it moved onto the retired 6, so both
  // values have to select the same theme.
  for (const bool writtenByAalu : {false, true}) {
    EXPECT_EQ(legacyTheme::migrateUiTheme(legacyTheme::LEGACY_CAROUSEL, writtenByAalu), legacyTheme::AALU_CAROUSEL);
  }
}

TEST(ThemeMigration, AaluThemeIndicesKeepTheirMeaning) {
  // The three indices AALU shared with upstream keep their theme.
  EXPECT_EQ(legacyTheme::migrateUiTheme(0, /*writtenByAalu=*/true), 0);
  EXPECT_EQ(legacyTheme::migrateUiTheme(1, /*writtenByAalu=*/true), 1);
  EXPECT_EQ(legacyTheme::migrateUiTheme(2, /*writtenByAalu=*/true), 2);
}

TEST(ThemeMigration, StoredThreeIsRecent6OnAnAaluDevice) {
  // AALU's RECENT6 and upstream's ROUNDEDRAFF are both stored as 3; AALU's skin
  // (now the flat home) is what a migrated device gets until a Recent 6 theme
  // is re-ported.
  EXPECT_EQ(legacyTheme::migrateUiTheme(legacyTheme::RECENT6, /*writtenByAalu=*/true), legacyTheme::AALU);
  EXPECT_EQ(legacyTheme::migrateUiTheme(legacyTheme::RECENT6, /*writtenByAalu=*/false), 3);
}

TEST(ThemeMigration, AaluHomeStyleLandsOnItsOwnTheme) {
  // AALU's homeStyle picked between its redesigned home (Flat) and its
  // carousel; each is re-ported as its own theme.
  constexpr uint8_t HOME_FLAT = 0;
  constexpr uint8_t HOME_CAROUSEL = 1;

  EXPECT_EQ(legacyTheme::migrateHomeStyle(HOME_FLAT), legacyTheme::AALU);
  EXPECT_EQ(legacyTheme::migrateHomeStyle(HOME_CAROUSEL), legacyTheme::AALU_CAROUSEL);
}
