#ifndef VALKEY_INTERNAL_DATABASE_INTERNAL_H
#define VALKEY_INTERNAL_DATABASE_INTERNAL_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace valkey {

constexpr double kEarthRadiusKm = 6372.8;
constexpr double kPi = 3.14159265358979323846;

enum class CommandKind {
  kUnknown,
  kSet,
  kGet,
  kStrlen,
  kAppend,
  kExpire,
  kTtl,
  kLpush,
  kRpush,
  kLpop,
  kRpop,
  kLlen,
  kLrange,
  kLindex,
  kLset,
  kLinsert,
  kSadd,
  kSrem,
  kSismember,
  kSmembers,
  kScard,
  kSunion,
  kSinter,
  kSdiff,
  kSmove,
  kGeoadd,
  kGeopos,
  kGeodist,
  kGeosearch,
  kGeosearchstore,
  kType,
  kDel,
  kExists,
  kKeys,
  kFlushdb,
  kConfig,
  kDbsize,
  kMemory,
};

bool IsFiniteDouble(double value);
bool EqualsCaseInsensitive(std::string_view lhs, std::string_view rhs);

double ToRadians(double degrees);
double HaversineKmRadians(double lon1_rad, double lat1_rad, double cos_lat1,
                          double lon2_rad, double lat2_rad, double cos_lat2);

std::string FormatDouble(double value);
bool GlobMatch(std::string_view pattern, std::string_view text);
long long NormalizeIndex(long long index, long long size);

bool IsValidLongitude(double lon);
bool IsValidLatitude(double lat);
bool IsValidCoordinatePair(double lon, double lat);

std::optional<double> ConvertFromKilometers(double distance_km,
                                            const std::string& unit_raw);
std::optional<double> ConvertToKilometers(double distance_value,
                                          const std::string& unit_raw);

CommandKind ParseCommand(std::string_view raw_command);

}  // namespace valkey

#endif
