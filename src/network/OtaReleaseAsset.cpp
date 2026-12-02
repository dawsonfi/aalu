#include "OtaReleaseAsset.h"

#include <cstdio>
#include <cstring>

namespace ota_release {

namespace {

const char* withoutVPrefix(const char* tag) { return tag[0] == 'v' ? tag + 1 : tag; }

}  // namespace

void buildAssetName(const char* tagName, const char* boardName, size_t boardNameLen, char* out, size_t outSize) {
  char deviceSuffix[32];
  const bool isCombinedC3 = boardNameLen == 2 && std::memcmp(boardName, "x4", 2) == 0;
  if (isCombinedC3) {
    std::snprintf(deviceSuffix, sizeof(deviceSuffix), "-x3-x4");
  } else {
    std::snprintf(deviceSuffix, sizeof(deviceSuffix), "-%.*s", static_cast<int>(boardNameLen), boardName);
  }
  std::snprintf(out, outSize, "aalu-%s%s.bin", withoutVPrefix(tagName), deviceSuffix);
}

bool isNewerTag(const char* tagName, const char* currentVersion) {
  if (tagName == nullptr || tagName[0] == '\0') return false;

  int latestMajor = 0;
  int latestMinor = 0;
  int latestPatch = 0;
  int currentMajor = 0;
  int currentMinor = 0;
  int currentPatch = 0;
  if (std::sscanf(withoutVPrefix(tagName), "%d.%d.%d", &latestMajor, &latestMinor, &latestPatch) != 3) return false;
  if (std::sscanf(withoutVPrefix(currentVersion), "%d.%d.%d", &currentMajor, &currentMinor, &currentPatch) != 3) {
    return false;
  }

  if (latestMajor != currentMajor) return latestMajor > currentMajor;
  if (latestMinor != currentMinor) return latestMinor > currentMinor;
  if (latestPatch != currentPatch) return latestPatch > currentPatch;

  // Equal segments: an RC build is still behind the release it precedes.
  return std::strstr(currentVersion, "-rc") != nullptr;
}

}  // namespace ota_release
