#include <gtest/gtest.h>

#include <string>

#include "activities/home/SeriesGrouping.h"

using SeriesGrouping::countCacheKey;
using SeriesGrouping::parentDir;
using SeriesGrouping::sameSeries;
using SeriesGrouping::seriesConflict;
using SeriesGrouping::seriesKey;
using SeriesGrouping::shouldGroup;

TEST(SeriesGrouping, SeriesKeyLowercasesAscii) { EXPECT_EQ(seriesKey("The Great Series"), "the great series"); }

TEST(SeriesGrouping, SeriesKeyCollapsesInternalWhitespaceRuns) {
  EXPECT_EQ(seriesKey("The   Great\tSeries"), "the great series");
  EXPECT_EQ(seriesKey("a \n b"), "a b");
}

TEST(SeriesGrouping, SeriesKeyTrimsOuterWhitespace) {
  EXPECT_EQ(seriesKey("   spaced   "), "spaced");
  EXPECT_EQ(seriesKey("\t\n x \r\n"), "x");
}

TEST(SeriesGrouping, SeriesKeyOfEmptyOrBlankIsEmpty) {
  EXPECT_EQ(seriesKey(""), "");
  EXPECT_EQ(seriesKey("   "), "");
}

TEST(SeriesGrouping, SameSeriesIgnoresCaseAndStrayWhitespace) {
  EXPECT_TRUE(sameSeries("Expanse", "  expanse "));
  EXPECT_TRUE(sameSeries("The  Expanse", "the expanse"));
  EXPECT_FALSE(sameSeries("Expanse", "Expanse 2"));
}

TEST(SeriesGrouping, SameSeriesRejectsMissingOrBlankNames) {
  EXPECT_FALSE(sameSeries("", ""));
  EXPECT_FALSE(sameSeries("Expanse", ""));
  EXPECT_FALSE(sameSeries("", "Expanse"));
  EXPECT_FALSE(sameSeries("   ", "expanse"));
}

TEST(SeriesGrouping, SeriesConflictOnlyWhenBothDeclareDifferentSeries) {
  EXPECT_TRUE(seriesConflict("Expanse", "Foundation"));
  EXPECT_TRUE(seriesConflict("Expanse", "Expanse 2"));
  EXPECT_FALSE(seriesConflict("Expanse", "  EXPANSE "));
  EXPECT_FALSE(seriesConflict("Expanse", ""));
  EXPECT_FALSE(seriesConflict("", "Expanse"));
  EXPECT_FALSE(seriesConflict("", ""));
}

TEST(SeriesGrouping, ParentDirStripsFilename) {
  EXPECT_EQ(parentDir("/books/a.epub"), "/books");
  EXPECT_EQ(parentDir("/books/series/a.epub"), "/books/series");
  EXPECT_EQ(parentDir("/books/"), "/books");
}

TEST(SeriesGrouping, ParentDirOfRootLevelEntryIsEmpty) {
  EXPECT_EQ(parentDir("a.epub"), "");
  EXPECT_EQ(parentDir("/a.epub"), "");
  EXPECT_EQ(parentDir(""), "");
}

TEST(SeriesGrouping, ShouldGroupMatchesSameSeriesAcrossFolders) {
  EXPECT_TRUE(shouldGroup("/books/a.epub", "Expanse", "/other/b.epub", "expanse"));
}

TEST(SeriesGrouping, ShouldGroupPrefersMetadataOverFolder) {
  EXPECT_TRUE(shouldGroup("/shelf-a/a.epub", "Expanse", "/shelf-b/b.epub", "Expanse"));
}

TEST(SeriesGrouping, ShouldGroupFallsBackToFolderWhenSeriesMissing) {
  EXPECT_TRUE(shouldGroup("/books/a.epub", "", "/books/b.epub", ""));
}

TEST(SeriesGrouping, ShouldGroupFolderFallbackToleratesOneSidedMetadata) {
  EXPECT_TRUE(shouldGroup("/books/a.epub", "Expanse", "/books/b.epub", ""));
  EXPECT_TRUE(shouldGroup("/books/a.epub", "", "/books/b.epub", "Expanse"));
}

TEST(SeriesGrouping, ShouldGroupVetoesConflictingSeriesInSameFolder) {
  EXPECT_FALSE(shouldGroup("/books/a.epub", "Expanse", "/books/b.epub", "Foundation"));
}

TEST(SeriesGrouping, ShouldGroupDoesNotFoldDifferentFoldersWithoutSeries) {
  EXPECT_FALSE(shouldGroup("/books/a.epub", "", "/other/b.epub", ""));
}

TEST(SeriesGrouping, ShouldGroupNeverFoldsRootLevelBooksByFolder) {
  EXPECT_FALSE(shouldGroup("a.epub", "", "b.epub", ""));
  EXPECT_FALSE(shouldGroup("/a.epub", "", "/b.epub", ""));
}

TEST(SeriesGrouping, ShouldGroupIsTrueForSingleBookStack) {
  EXPECT_TRUE(shouldGroup("/books/a.epub", "Expanse", "/books/a.epub", "Expanse"));
  EXPECT_TRUE(shouldGroup("/books/a.epub", "", "/books/a.epub", ""));
}

TEST(SeriesGrouping, ShouldGroupWithEmptyInputIsFalse) { EXPECT_FALSE(shouldGroup("", "", "", "")); }

TEST(SeriesGrouping, CountCacheKeyUsesNormalisedSeriesName) {
  EXPECT_EQ(countCacheKey("/books/a.epub", "The  Expanse"), "the expanse");
}

TEST(SeriesGrouping, CountCacheKeyFallsBackToFolder) {
  EXPECT_EQ(countCacheKey("/books/a.epub", ""), "dir:/books");
  EXPECT_EQ(countCacheKey("/books/series/a.epub", ""), "dir:/books/series");
}

TEST(SeriesGrouping, CountCacheKeyEmptyForRootLevelBookWithoutSeries) {
  EXPECT_EQ(countCacheKey("a.epub", ""), "");
  EXPECT_EQ(countCacheKey("/a.epub", ""), "");
}
