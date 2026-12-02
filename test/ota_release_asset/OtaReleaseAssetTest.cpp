#include "network/OtaReleaseAsset.h"

#include <ReleaseJsonParser.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

namespace {

std::string assetFor(const char* tag, const char* boardName) {
  char out[64] = {};
  ota_release::buildAssetName(tag, boardName, std::strlen(boardName), out, sizeof(out));
  return out;
}

void feedAll(ReleaseJsonParser& parser, const char* json) { parser.feed(json, std::strlen(json)); }

// The nine assets `.github/workflows/release.yml` asserts before it publishes
// v4.0.0, each with a distinct download URL so a pick can be attributed.
constexpr char releaseJson[] = R"({
  "tag_name": "v4.0.0",
  "assets": [
    {"name": "aalu-4.0.0-x3-x4.bin", "browser_download_url": "https://dl/x3-x4", "size": 100},
    {"name": "aalu-4.0.0-sticky.bin", "browser_download_url": "https://dl/sticky", "size": 101},
    {"name": "aalu-4.0.0-x4pro.bin", "browser_download_url": "https://dl/x4pro", "size": 102},
    {"name": "aalu-4.0.0-x4c.bin", "browser_download_url": "https://dl/x4c", "size": 103},
    {"name": "aalu-4.0.0-papermono.bin", "browser_download_url": "https://dl/papermono", "size": 104},
    {"name": "aalu-4.0.0-metalio_eink4.bin", "browser_download_url": "https://dl/metalio_eink4", "size": 105},
    {"name": "aalu-4.0.0-eego_a4.bin", "browser_download_url": "https://dl/eego_a4", "size": 106},
    {"name": "aalu-4.0.0-picco.bin", "browser_download_url": "https://dl/picco", "size": 107},
    {"name": "aalu-4.0.0-onepage.bin", "browser_download_url": "https://dl/onepage", "size": 108}
  ]
})";

// Picks the download URL of the asset name built for the given board tag, or
// "-" when the release carries no such asset.
std::string pick(const char* tag, const char* boardName) {
  ReleaseJsonParser parser;
  parser.setFirmwareAssetName(assetFor(tag, boardName).c_str());
  feedAll(parser, releaseJson);
  return parser.foundFirmware() ? parser.getFirmwareUrl() : "-";
}

TEST(OtaReleaseAsset, BuildsTheNameTheReleasePublishes) {
  EXPECT_EQ(assetFor("v4.0.0", "x4"), "aalu-4.0.0-x3-x4.bin");
  EXPECT_EQ(assetFor("v4.0.0", "x4pro"), "aalu-4.0.0-x4pro.bin");
  EXPECT_EQ(assetFor("v4.0.0", "sticky"), "aalu-4.0.0-sticky.bin");
  EXPECT_EQ(assetFor("v4.0.0", "papermono"), "aalu-4.0.0-papermono.bin");
  EXPECT_EQ(assetFor("v4.0.0", "x4c"), "aalu-4.0.0-x4c.bin");
  EXPECT_EQ(assetFor("v4.0.0", "metalio_eink4"), "aalu-4.0.0-metalio_eink4.bin");
  EXPECT_EQ(assetFor("v4.0.0", "eego_a4"), "aalu-4.0.0-eego_a4.bin");
  EXPECT_EQ(assetFor("v4.0.0", "picco"), "aalu-4.0.0-picco.bin");
  EXPECT_EQ(assetFor("v4.0.0", "onepage"), "aalu-4.0.0-onepage.bin");
}

TEST(OtaReleaseAsset, StripsTheTagPrefixTheAssetNameDoesNotCarry) {
  EXPECT_EQ(assetFor("4.0.0", "x4pro"), "aalu-4.0.0-x4pro.bin");
}

TEST(OtaReleaseAsset, SelectsTheRightAssetPerBoard) {
  EXPECT_EQ(pick("v4.0.0", "x4"), "https://dl/x3-x4");
  EXPECT_EQ(pick("v4.0.0", "x4pro"), "https://dl/x4pro");
  EXPECT_EQ(pick("v4.0.0", "sticky"), "https://dl/sticky");
  EXPECT_EQ(pick("v4.0.0", "papermono"), "https://dl/papermono");
  EXPECT_EQ(pick("v4.0.0", "x4c"), "https://dl/x4c");
  EXPECT_EQ(pick("v4.0.0", "metalio_eink4"), "https://dl/metalio_eink4");
  EXPECT_EQ(pick("v4.0.0", "eego_a4"), "https://dl/eego_a4");
  EXPECT_EQ(pick("v4.0.0", "picco"), "https://dl/picco");
  EXPECT_EQ(pick("v4.0.0", "onepage"), "https://dl/onepage");
}

TEST(OtaReleaseAsset, SelectsNothingForABoardTheReleaseDoesNotPublish) {
  EXPECT_EQ(pick("v4.0.0", "m5paper"), "-");
}

TEST(OtaReleaseAsset, DoesNotFallBackToAStaleVersionOfAnotherBoard) {
  ReleaseJsonParser parser;
  parser.setFirmwareAssetName(assetFor("v4.1.0", "x4pro").c_str());
  feedAll(parser, releaseJson);
  EXPECT_FALSE(parser.foundFirmware());
  EXPECT_TRUE(parser.foundTag());
}

TEST(OtaReleaseTag, EqualSegmentsBehindTheVPrefixAreNotAnUpdate) {
  EXPECT_FALSE(ota_release::isNewerTag("v3.3.0", "3.3.0"));
}

TEST(OtaReleaseTag, ComparesEachSegment) {
  EXPECT_TRUE(ota_release::isNewerTag("v4.0.0", "3.3.0"));
  EXPECT_TRUE(ota_release::isNewerTag("v3.4.0", "3.3.9"));
  EXPECT_TRUE(ota_release::isNewerTag("v3.3.1", "3.3.0"));
  EXPECT_FALSE(ota_release::isNewerTag("v3.3.0", "3.4.0"));
}

TEST(OtaReleaseTag, DoesNotOfferADowngrade) {
  EXPECT_FALSE(ota_release::isNewerTag("v3.2.0", "3.3.0"));
  EXPECT_FALSE(ota_release::isNewerTag("v2.9.9", "3.0.0"));
}

TEST(OtaReleaseTag, RejectsTagsAndVersionsWithoutThreeSegments) {
  EXPECT_FALSE(ota_release::isNewerTag("v4.0", "3.3.0"));
  EXPECT_FALSE(ota_release::isNewerTag("v4.0.0", "sim"));
  EXPECT_FALSE(ota_release::isNewerTag("", "3.3.0"));
}

TEST(OtaReleaseTag, OffersTheReleaseOverTheRcItPrecedes) {
  EXPECT_TRUE(ota_release::isNewerTag("v3.3.0", "3.3.0-rc"));
}

}  // namespace
