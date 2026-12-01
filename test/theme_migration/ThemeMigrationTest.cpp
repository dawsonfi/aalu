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

TEST(ThemeMigration, AppendedAaluThemesKeepTheirStoredIndex) {
  // AALU and AALU Flat sit above every legacy index, so a settings file that
  // already names one is left alone.
  for (const uint8_t stored : {legacyTheme::AALU, legacyTheme::AALU_FLAT}) {
    for (const bool writtenByAalu : {false, true}) {
      EXPECT_EQ(legacyTheme::migrateUiTheme(stored, writtenByAalu), stored);
    }
  }
}

TEST(ThemeMigration, AaluThemeIndicesKeepTheirMeaning) {
  // The three indices AALU shared with upstream keep their theme.
  EXPECT_EQ(legacyTheme::migrateUiTheme(0, /*writtenByAalu=*/true), 0);
  EXPECT_EQ(legacyTheme::migrateUiTheme(1, /*writtenByAalu=*/true), 1);
  EXPECT_EQ(legacyTheme::migrateUiTheme(2, /*writtenByAalu=*/true), 2);
}

TEST(ThemeMigration, StoredThreeIsRecent6OnAnAaluDevice) {
  // AALU's RECENT6 and upstream's ROUNDEDRAFF are both stored as 3; the AALU
  // theme (skin plus upstream's Classic home) is what a migrated device gets
  // until a Recent 6 theme is re-ported.
  EXPECT_EQ(legacyTheme::migrateUiTheme(legacyTheme::RECENT6, /*writtenByAalu=*/true), legacyTheme::AALU);
  EXPECT_EQ(legacyTheme::migrateUiTheme(legacyTheme::RECENT6, /*writtenByAalu=*/false), 3);
}

TEST(ThemeMigration, AaluHomeStyleLandsOnItsOwnTheme) {
  // AALU's homeStyle picked between its redesigned home (Flat) and its
  // carousel. The flat home is re-ported as its own theme; the carousel is not
  // yet, so it keeps the AALU skin.
  constexpr uint8_t HOME_FLAT = 0;
  constexpr uint8_t HOME_CAROUSEL = 1;

  EXPECT_EQ(legacyTheme::migrateHomeStyle(HOME_FLAT), legacyTheme::AALU_FLAT);
  EXPECT_EQ(legacyTheme::migrateHomeStyle(HOME_CAROUSEL), legacyTheme::AALU);
}
