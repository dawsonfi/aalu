#pragma once

#include <string>

namespace SeriesGrouping {

// Normalised match key: lowercased ASCII, internal whitespace runs collapsed to
// a single space, outer whitespace trimmed.
std::string seriesKey(const std::string& s);

bool sameSeries(const std::string& a, const std::string& b);

bool seriesConflict(const std::string& a, const std::string& b);

std::string parentDir(const std::string& path);

// Two books group when they share a series name, or live in the same non-root
// folder without declaring conflicting series. Same-folder is the user's intent
// signal for books whose metadata is missing or inconsistent.
bool shouldGroup(const std::string& aPath, const std::string& aSeriesName, const std::string& bPath,
                 const std::string& bSeriesName);

std::string countCacheKey(const std::string& path, const std::string& seriesName);

}  // namespace SeriesGrouping
