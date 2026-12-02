#pragma once

#include <cstddef>

namespace ota_release {

// Name of the firmware asset an AALU release publishes for a board, as
// ".github/workflows/release.yml" builds it: "aalu-<version>-<device>.bin".
// <device> is the board tag from FirmwareBoardTag.h, except the combined C3
// image, which is tagged "x4" but published as "x3-x4". The release tag is
// 'v'-prefixed ("v4.0.0") while the version inside the asset name is not
// ("aalu-4.0.0-x4pro.bin"), so the prefix has to come off here.
void buildAssetName(const char* tagName, const char* boardName, size_t boardNameLen, char* out, size_t outSize);

// True when the release tag names a newer build than currentVersion. A leading
// 'v' on either side is ignored, so a tag equal to the installed version is not
// an update. An installed version ahead of the release reports no update: the
// updater never offers a downgrade.
bool isNewerTag(const char* tagName, const char* currentVersion);

}  // namespace ota_release
