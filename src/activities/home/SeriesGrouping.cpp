#include "SeriesGrouping.h"

namespace SeriesGrouping {

std::string seriesKey(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  bool prevSpace = true;
  for (char c : s) {
    const bool isSpace = (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    if (isSpace) {
      if (!prevSpace) out.push_back(' ');
      prevSpace = true;
      continue;
    }
    char lc = c;
    if (lc >= 'A' && lc <= 'Z') lc = static_cast<char>(lc + 32);
    out.push_back(lc);
    prevSpace = false;
  }
  if (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

bool sameSeries(const std::string& a, const std::string& b) {
  if (a.empty() || b.empty()) return false;
  return seriesKey(a) == seriesKey(b);
}

bool seriesConflict(const std::string& a, const std::string& b) {
  if (a.empty() || b.empty()) return false;
  return seriesKey(a) != seriesKey(b);
}

std::string parentDir(const std::string& path) {
  const auto slash = path.find_last_of('/');
  if (slash == std::string::npos) return {};
  return path.substr(0, slash);
}

bool shouldGroup(const std::string& aPath, const std::string& aSeriesName, const std::string& bPath,
                 const std::string& bSeriesName) {
  if (sameSeries(aSeriesName, bSeriesName)) return true;
  if (seriesConflict(aSeriesName, bSeriesName)) return false;
  const std::string da = parentDir(aPath);
  const std::string db = parentDir(bPath);
  if (da.empty() || db.empty()) return false;
  return da == db;
}

std::string countCacheKey(const std::string& path, const std::string& seriesName) {
  if (!seriesName.empty()) return seriesKey(seriesName);
  const std::string dir = parentDir(path);
  if (dir.empty()) return {};
  return std::string("dir:") + dir;
}

}  // namespace SeriesGrouping
