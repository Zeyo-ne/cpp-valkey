#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

#include "valkey/internal/database_internal.h"
#include "valkey/parsing.h"

namespace valkey {

namespace {

enum class DistanceUnit {
  kInvalid,
  kKilometers,
  kMeters,
  kMiles,
  kFeet,
};

DistanceUnit ParseDistanceUnit(std::string_view unit_raw) {
  switch (unit_raw.size()) {
    case 1: {
      const char c0 = static_cast<char>(
          std::toupper(static_cast<unsigned char>(unit_raw[0])));
      return c0 == 'M' ? DistanceUnit::kMeters : DistanceUnit::kInvalid;
    }
    case 2: {
      const char c0 = static_cast<char>(
          std::toupper(static_cast<unsigned char>(unit_raw[0])));
      const char c1 = static_cast<char>(
          std::toupper(static_cast<unsigned char>(unit_raw[1])));
      if (c0 == 'K' && c1 == 'M') {
        return DistanceUnit::kKilometers;
      }
      if (c0 == 'M' && c1 == 'I') {
        return DistanceUnit::kMiles;
      }
      if (c0 == 'F' && c1 == 'T') {
        return DistanceUnit::kFeet;
      }
      return DistanceUnit::kInvalid;
    }
    default:
      return DistanceUnit::kInvalid;
  }
}

}  // namespace

bool IsFiniteDouble(double value) { return std::isfinite(value) != 0; }

std::string FormatDouble(double value) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(6) << value;
  std::string text = out.str();
  while (!text.empty() && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  if (text.empty()) {
    return "0";
  }
  return text;
}

bool GlobMatch(std::string_view pattern, std::string_view text) {
  std::size_t pattern_index = 0;
  std::size_t text_index = 0;
  std::size_t star_pattern_index = std::string_view::npos;
  std::size_t star_text_index = 0;

  while (text_index < text.size()) {
    const bool direct_match = pattern_index < pattern.size() &&
                              (pattern[pattern_index] == '?' ||
                               pattern[pattern_index] == text[text_index]);

    if (direct_match) {
      ++pattern_index;
      ++text_index;
      continue;
    }

    const bool has_star =
        pattern_index < pattern.size() && pattern[pattern_index] == '*';
    if (has_star) {
      star_pattern_index = pattern_index++;
      star_text_index = text_index;
      continue;
    }

    if (star_pattern_index != std::string_view::npos) {
      pattern_index = star_pattern_index + 1;
      text_index = ++star_text_index;
      continue;
    }

    return false;
  }

  while (pattern_index < pattern.size() && pattern[pattern_index] == '*') {
    ++pattern_index;
  }
  return pattern_index == pattern.size();
}

bool EqualsCaseInsensitive(std::string_view lhs, std::string_view rhs) {
  if (lhs.size() != rhs.size()) {
    return false;
  }
  for (std::size_t i = 0; i < lhs.size(); ++i) {
    const auto l = static_cast<unsigned char>(lhs[i]);
    const auto r = static_cast<unsigned char>(rhs[i]);
    if (std::toupper(l) != std::toupper(r)) {
      return false;
    }
  }
  return true;
}

double ToRadians(double degrees) { return degrees * kPi / 180.0; }

double HaversineKmRadians(double lon1_rad, double lat1_rad, double cos_lat1,
                          double lon2_rad, double lat2_rad, double cos_lat2) {
  const double d_lat = lat2_rad - lat1_rad;
  const double d_lon = lon2_rad - lon1_rad;
  const double sin_dlat = std::sin(d_lat / 2.0);
  const double sin_dlon = std::sin(d_lon / 2.0);
  const double a =
      sin_dlat * sin_dlat + cos_lat1 * cos_lat2 * sin_dlon * sin_dlon;
  const double c = 2.0 * std::asin(std::sqrt(a));
  return kEarthRadiusKm * c;
}

long long NormalizeIndex(long long index, long long size) {
  if (index < 0) {
    index += size;
  }
  return index;
}

bool IsValidLongitude(double lon) {
  return IsFiniteDouble(lon) && lon >= -180.0 && lon <= 180.0;
}

bool IsValidLatitude(double lat) {
  return IsFiniteDouble(lat) && lat >= -90.0 && lat <= 90.0;
}

bool IsValidCoordinatePair(double lon, double lat) {
  return IsValidLongitude(lon) && IsValidLatitude(lat);
}

std::optional<double> ConvertFromKilometers(double distance_km,
                                            const std::string& unit_raw) {
  switch (ParseDistanceUnit(unit_raw)) {
    case DistanceUnit::kKilometers:
      return distance_km;
    case DistanceUnit::kMeters:
      return distance_km * 1000.0;
    case DistanceUnit::kMiles:
      return distance_km * 0.621371;
    case DistanceUnit::kFeet:
      return distance_km * 3280.839895;
    case DistanceUnit::kInvalid:
      return std::nullopt;
  }
  return std::nullopt;
}

std::optional<double> ConvertToKilometers(double distance_value,
                                          const std::string& unit_raw) {
  switch (ParseDistanceUnit(unit_raw)) {
    case DistanceUnit::kKilometers:
      return distance_value;
    case DistanceUnit::kMeters:
      return distance_value / 1000.0;
    case DistanceUnit::kMiles:
      return distance_value / 0.621371;
    case DistanceUnit::kFeet:
      return distance_value / 3280.839895;
    case DistanceUnit::kInvalid:
      return std::nullopt;
  }
  return std::nullopt;
}

CommandKind ParseCommand(std::string_view raw_command) {
  const std::string command = ToUpper(raw_command);
  switch (command.size()) {
    case 3:
      if (command == "SET") {
        return CommandKind::kSet;
      }
      if (command == "GET") {
        return CommandKind::kGet;
      }
      if (command == "TTL") {
        return CommandKind::kTtl;
      }
      if (command == "DEL") {
        return CommandKind::kDel;
      }
      return CommandKind::kUnknown;
    case 4:
      if (command == "TYPE") {
        return CommandKind::kType;
      }
      if (command == "KEYS") {
        return CommandKind::kKeys;
      }
      if (command == "LLEN") {
        return CommandKind::kLlen;
      }
      if (command == "LPOP") {
        return CommandKind::kLpop;
      }
      if (command == "RPOP") {
        return CommandKind::kRpop;
      }
      if (command == "LSET") {
        return CommandKind::kLset;
      }
      if (command == "SADD") {
        return CommandKind::kSadd;
      }
      if (command == "SREM") {
        return CommandKind::kSrem;
      }
      return CommandKind::kUnknown;
    case 5:
      if (command == "LPUSH") {
        return CommandKind::kLpush;
      }
      if (command == "RPUSH") {
        return CommandKind::kRpush;
      }
      if (command == "SCARD") {
        return CommandKind::kScard;
      }
      if (command == "SMOVE") {
        return CommandKind::kSmove;
      }
      if (command == "SDIFF") {
        return CommandKind::kSdiff;
      }
      return CommandKind::kUnknown;
    case 6:
      if (command == "STRLEN") {
        return CommandKind::kStrlen;
      }
      if (command == "APPEND") {
        return CommandKind::kAppend;
      }
      if (command == "EXPIRE") {
        return CommandKind::kExpire;
      }
      if (command == "LINDEX") {
        return CommandKind::kLindex;
      }
      if (command == "LRANGE") {
        return CommandKind::kLrange;
      }
      if (command == "SUNION") {
        return CommandKind::kSunion;
      }
      if (command == "SINTER") {
        return CommandKind::kSinter;
      }
      if (command == "GEOADD") {
        return CommandKind::kGeoadd;
      }
      if (command == "GEOPOS") {
        return CommandKind::kGeopos;
      }
      if (command == "CONFIG") {
        return CommandKind::kConfig;
      }
      if (command == "DBSIZE") {
        return CommandKind::kDbsize;
      }
      if (command == "EXISTS") {
        return CommandKind::kExists;
      }
      if (command == "MEMORY") {
        return CommandKind::kMemory;
      }
      return CommandKind::kUnknown;
    case 7:
      if (command == "LINSERT") {
        return CommandKind::kLinsert;
      }
      if (command == "GEODIST") {
        return CommandKind::kGeodist;
      }
      if (command == "FLUSHDB") {
        return CommandKind::kFlushdb;
      }
      return CommandKind::kUnknown;
    case 8:
      if (command == "SMEMBERS") {
        return CommandKind::kSmembers;
      }
      return CommandKind::kUnknown;
    case 9:
      if (command == "SISMEMBER") {
        return CommandKind::kSismember;
      }
      if (command == "GEOSEARCH") {
        return CommandKind::kGeosearch;
      }
      return CommandKind::kUnknown;
    case 14:
      if (command == "GEOSEARCHSTORE") {
        return CommandKind::kGeosearchstore;
      }
      return CommandKind::kUnknown;
    default:
      return CommandKind::kUnknown;
  }
}

}  // namespace valkey
