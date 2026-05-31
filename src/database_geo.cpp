#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {

namespace {

constexpr double kGeoCellSizeDegrees = 1.0;
constexpr double kKmPerDegreeLatitude = 111.32;
constexpr double kCosEpsilon = 1e-12;
constexpr int kGeoLonCellCount = static_cast<int>(360.0 / kGeoCellSizeDegrees);
constexpr int kGeoLatCellCount = static_cast<int>(180.0 / kGeoCellSizeDegrees);

int ClampLatitudeCellIndex(int index) {
  if (index < 0) {
    return 0;
  }
  if (index >= kGeoLatCellCount) {
    return kGeoLatCellCount - 1;
  }
  return index;
}

int WrapLongitudeCellIndex(int index) {
  const int wrapped = index % kGeoLonCellCount;
  return wrapped >= 0 ? wrapped : wrapped + kGeoLonCellCount;
}

int LatitudeToCellIndex(double lat) {
  int index = static_cast<int>(std::floor((lat + 90.0) / kGeoCellSizeDegrees));
  return ClampLatitudeCellIndex(index);
}

int LongitudeToCellIndex(double lon) {
  int index = static_cast<int>(std::floor((lon + 180.0) / kGeoCellSizeDegrees));
  if (index >= kGeoLonCellCount) {
    index = kGeoLonCellCount - 1;
  }
  return WrapLongitudeCellIndex(index);
}

std::int64_t MakeGeoCellKey(int lon_cell, int lat_cell) {
  const std::uint32_t lon = static_cast<std::uint32_t>(lon_cell);
  const std::int64_t lat = static_cast<std::int64_t>(lat_cell);
  return (lat << 32) | lon;
}

void RemoveMemberFromCellBucket(auto& geo, std::int64_t cell_key,
                                const std::string& member) {
  const auto cell_it = geo.cells.find(cell_key);
  if (cell_it == geo.cells.end()) {
    return;
  }

  auto& bucket = cell_it->second;
  const auto member_it = std::find(bucket.begin(), bucket.end(), member);
  if (member_it != bucket.end()) {
    *member_it = std::move(bucket.back());
    bucket.pop_back();
  }
  if (bucket.empty()) {
    geo.cells.erase(cell_it);
  }
}

void AddMemberToCellBucket(auto& geo, std::int64_t cell_key,
                           const std::string& member) {
  geo.cells[cell_key].push_back(member);
}

bool ShouldSearchAllLongitudeCells(double lat_min, double lat_max,
                                   double radius_km) {
  const double max_abs_lat = std::max(std::abs(lat_min), std::abs(lat_max));
  const double min_cos = std::cos(ToRadians(max_abs_lat));
  if (std::abs(min_cos) <= kCosEpsilon) {
    return true;
  }

  const double delta_lon = radius_km / (kKmPerDegreeLatitude * min_cos);
  return delta_lon >= 180.0;
}

std::pair<int, int> LongitudeRawCellWindow(double query_lon, double radius_km,
                                           double lat_min, double lat_max) {
  const double max_abs_lat = std::max(std::abs(lat_min), std::abs(lat_max));
  const double min_cos = std::cos(ToRadians(max_abs_lat));
  const double delta_lon = radius_km / (kKmPerDegreeLatitude * min_cos);
  const double lon_min = query_lon - delta_lon;
  const double lon_max = query_lon + delta_lon;
  const int raw_start =
      static_cast<int>(std::floor((lon_min + 180.0) / kGeoCellSizeDegrees));
  const int raw_end =
      static_cast<int>(std::floor((lon_max + 180.0) / kGeoCellSizeDegrees));
  return {raw_start, raw_end};
}

template <typename GeoType>
void AppendHitsFromCell(const GeoType& geo, std::int64_t cell_key,
                        double query_lon_rad, double query_lat_rad,
                        double query_cos_lat, double radius_km,
                        std::vector<std::pair<std::string, double>>& hits) {
  const auto cell_it = geo.cells.find(cell_key);
  if (cell_it == geo.cells.end()) {
    return;
  }

  for (const auto& member : cell_it->second) {
    const auto point_it = geo.points.find(member);
    if (point_it == geo.points.end()) {
      continue;
    }
    const auto& point = point_it->second;
    const double distance_km =
        HaversineKmRadians(query_lon_rad, query_lat_rad, query_cos_lat,
                           point.lon_rad, point.lat_rad, point.cos_lat);
    if (distance_km <= radius_km) {
      hits.emplace_back(member, distance_km);
    }
  }
}

}  // namespace

Reply Database::ExecuteGeoadd(const std::vector<std::string>& args) {
  if (args.size() < 4 || ((args.size() - 1) % 3 != 0)) {
    return WrongArgCount("geoadd");
  }

  const std::string key = args[0];
  std::vector<std::tuple<double, double, std::string>> members;
  members.reserve((args.size() - 1) / 3);

  for (std::size_t i = 1; i < args.size(); i += 3) {
    auto lon_opt = ParseDouble(args[i]);
    auto lat_opt = ParseDouble(args[i + 1]);
    if (!lon_opt.has_value() || !lat_opt.has_value() ||
        !IsValidCoordinatePair(*lon_opt, *lat_opt)) {
      return Reply::Error("invalid longitude, latitude pair");
    }
    members.emplace_back(*lon_opt, *lat_opt, args[i + 2]);
  }

  return MutateWithMemoryCheck([&]() {
    auto it = store_.find(key);
    if (it == store_.end()) {
      Entry entry;
      entry.value = Geo{};
      entry.expire_at = std::nullopt;
      it = store_.emplace(key, std::move(entry)).first;
    }
    if (!std::holds_alternative<Geo>(it->second.value)) {
      return WrongType();
    }

    auto& geo = std::get<Geo>(it->second.value);
    long long added = 0;
    for (const auto& [lon, lat, member] : members) {
      const double lon_rad = ToRadians(lon);
      const double lat_rad = ToRadians(lat);
      const int lon_cell = LongitudeToCellIndex(lon);
      const int lat_cell = LatitudeToCellIndex(lat);
      GeoPoint point;
      point.lon = lon;
      point.lat = lat;
      point.lon_rad = lon_rad;
      point.lat_rad = lat_rad;
      point.cos_lat = std::cos(lat_rad);
      point.cell_key = MakeGeoCellKey(lon_cell, lat_cell);

      auto insert_result = geo.points.emplace(member, point);
      if (!insert_result.second) {
        const auto previous_cell_key = insert_result.first->second.cell_key;
        insert_result.first->second = point;
        if (previous_cell_key != point.cell_key) {
          RemoveMemberFromCellBucket(geo, previous_cell_key, member);
          AddMemberToCellBucket(geo, point.cell_key, member);
        }
      } else {
        AddMemberToCellBucket(geo, point.cell_key, member);
        ++added;
      }
    }
    return Reply::Integer(added);
  });
}

Reply Database::ExecuteGeopos(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("geopos");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Array(std::vector<std::string>(args.size() - 1, "(nil)"));
  }
  if (!std::holds_alternative<Geo>(it->second.value)) {
    return WrongType();
  }

  const auto& geo = std::get<Geo>(it->second.value);
  std::vector<std::string> out;
  out.reserve(args.size() - 1);

  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto member_it = geo.points.find(args[i]);
    if (member_it == geo.points.end()) {
      out.emplace_back("(nil)");
    } else {
      out.push_back(FormatDouble(member_it->second.lon) + "," +
                    FormatDouble(member_it->second.lat));
    }
  }

  return Reply::Array(std::move(out));
}

Reply Database::ExecuteGeodist(const std::vector<std::string>& args) {
  if (args.size() != 3 && args.size() != 4) {
    return WrongArgCount("geodist");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Nil();
  }
  if (!std::holds_alternative<Geo>(it->second.value)) {
    return WrongType();
  }

  const std::string unit = args.size() == 4 ? args[3] : "m";

  const auto& geo = std::get<Geo>(it->second.value);
  const auto first_it = geo.points.find(args[1]);
  const auto second_it = geo.points.find(args[2]);
  if (first_it == geo.points.end() || second_it == geo.points.end()) {
    return Reply::Nil();
  }

  const double distance_km =
      HaversineKmRadians(first_it->second.lon_rad, first_it->second.lat_rad,
                         first_it->second.cos_lat, second_it->second.lon_rad,
                         second_it->second.lat_rad, second_it->second.cos_lat);
  const auto converted = ConvertFromKilometers(distance_km, unit);
  if (!converted.has_value()) {
    return Reply::Error("unsupported unit provided");
  }

  return Reply::BulkString(FormatDouble(*converted));
}

Reply Database::ExecuteGeosearch(const std::vector<std::string>& args) {
  if (args.size() < 7) {
    return WrongArgCount("geosearch");
  }

  if (!EqualsCaseInsensitive(args[1], "FROMLONLAT") ||
      !EqualsCaseInsensitive(args[4], "BYRADIUS")) {
    return Reply::Error("syntax error");
  }

  auto lon_opt = ParseDouble(args[2]);
  auto lat_opt = ParseDouble(args[3]);
  auto radius_opt = ParseDouble(args[5]);
  if (!lon_opt.has_value() || !lat_opt.has_value() || !radius_opt.has_value() ||
      !IsValidCoordinatePair(*lon_opt, *lat_opt) ||
      !IsFiniteDouble(*radius_opt) || *radius_opt < 0.0) {
    return Reply::Error("invalid arguments");
  }

  const auto radius_km_opt = ConvertToKilometers(*radius_opt, args[6]);
  if (!radius_km_opt.has_value()) {
    return Reply::Error("unsupported unit provided");
  }

  bool ascending = true;
  std::optional<long long> count;

  std::size_t index = 7;
  while (index < args.size()) {
    if (EqualsCaseInsensitive(args[index], "ASC")) {
      ascending = true;
      ++index;
      continue;
    }
    if (EqualsCaseInsensitive(args[index], "DESC")) {
      ascending = false;
      ++index;
      continue;
    }
    if (EqualsCaseInsensitive(args[index], "COUNT")) {
      if (index + 1 >= args.size()) {
        return Reply::Error("syntax error");
      }
      auto count_opt = ParseLongLong(args[index + 1]);
      if (!count_opt.has_value() || *count_opt <= 0) {
        return Reply::Error("COUNT must be a positive integer");
      }
      count = *count_opt;
      index += 2;
      continue;
    }
    return Reply::Error("syntax error");
  }

  if (geosearch_cache_.valid && geosearch_cache_.epoch == mutation_epoch_ &&
      geosearch_cache_.keys == args) {
    return Reply::Array(geosearch_cache_.result);
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    geosearch_cache_.valid = true;
    geosearch_cache_.epoch = mutation_epoch_;
    geosearch_cache_.keys = args;
    geosearch_cache_.result.clear();
    return Reply::Array({});
  }
  if (!std::holds_alternative<Geo>(it->second.value)) {
    return WrongType();
  }

  const auto& geo = std::get<Geo>(it->second.value);
  const double query_lon = *lon_opt;
  const double query_lat = *lat_opt;
  const double query_lon_rad = ToRadians(query_lon);
  const double query_lat_rad = ToRadians(query_lat);
  const double query_cos_lat = std::cos(query_lat_rad);
  const double radius_km = *radius_km_opt;
  const double delta_lat = radius_km / kKmPerDegreeLatitude;
  const double lat_min = std::max(-90.0, query_lat - delta_lat);
  const double lat_max = std::min(90.0, query_lat + delta_lat);
  const int lat_start = LatitudeToCellIndex(lat_min);
  const int lat_end = LatitudeToCellIndex(lat_max);
  const bool full_lon_scan =
      ShouldSearchAllLongitudeCells(lat_min, lat_max, radius_km);

  std::vector<std::pair<std::string, double>> hits;
  hits.reserve(geo.points.size());
  if (full_lon_scan) {
    for (int lat_cell = lat_start; lat_cell <= lat_end; ++lat_cell) {
      for (int lon_cell = 0; lon_cell < kGeoLonCellCount; ++lon_cell) {
        AppendHitsFromCell(geo, MakeGeoCellKey(lon_cell, lat_cell),
                           query_lon_rad, query_lat_rad, query_cos_lat,
                           radius_km, hits);
      }
    }
  } else {
    const auto [raw_lon_start, raw_lon_end] =
        LongitudeRawCellWindow(query_lon, radius_km, lat_min, lat_max);
    const int raw_span = raw_lon_end - raw_lon_start + 1;
    const int lon_span = std::min(raw_span, kGeoLonCellCount);
    for (int lat_cell = lat_start; lat_cell <= lat_end; ++lat_cell) {
      for (int offset = 0; offset < lon_span; ++offset) {
        const int lon_cell = WrapLongitudeCellIndex(raw_lon_start + offset);
        AppendHitsFromCell(geo, MakeGeoCellKey(lon_cell, lat_cell),
                           query_lon_rad, query_lat_rad, query_cos_lat,
                           radius_km, hits);
      }
    }
  }

  const std::size_t limit =
      count.has_value()
          ? std::min<std::size_t>(hits.size(), static_cast<std::size_t>(*count))
          : hits.size();

  const auto compare_hits = [&](const auto& lhs, const auto& rhs) {
    if (lhs.second == rhs.second) {
      return lhs.first < rhs.first;
    }
    return ascending ? lhs.second < rhs.second : lhs.second > rhs.second;
  };

  if (limit < hits.size()) {
    auto limit_it = hits.begin() + static_cast<std::ptrdiff_t>(limit);
    std::nth_element(hits.begin(), limit_it, hits.end(), compare_hits);
    std::sort(hits.begin(), limit_it, compare_hits);
  } else {
    std::sort(hits.begin(), hits.end(), compare_hits);
  }

  std::vector<std::string> out;
  out.reserve(limit);
  for (std::size_t i = 0; i < limit; ++i) {
    out.push_back(hits[i].first);
  }

  geosearch_cache_.valid = true;
  geosearch_cache_.epoch = mutation_epoch_;
  geosearch_cache_.keys = args;
  geosearch_cache_.result = std::move(out);
  return Reply::Array(geosearch_cache_.result);
}

Reply Database::ExecuteGeosearchstore(const std::vector<std::string>& args) {
  if (args.size() < 8) {
    return WrongArgCount("geosearchstore");
  }

  const std::string destination = args[0];
  const std::string source = args[1];

  std::vector<std::string> geosearch_args;
  geosearch_args.reserve(args.size() - 1);
  geosearch_args.push_back(source);
  geosearch_args.insert(geosearch_args.end(), args.begin() + 2, args.end());

  Reply search_reply = ExecuteGeosearch(geosearch_args);
  if (search_reply.IsError()) {
    return search_reply;
  }

  const auto source_it = store_.find(source);
  if (source_it != store_.end() &&
      !std::holds_alternative<Geo>(source_it->second.value)) {
    return WrongType();
  }

  if (search_reply.type != ReplyType::kArray) {
    return Reply::Error("internal geosearch error");
  }

  return MutateWithMemoryCheck([&]() {
    Geo new_geo;
    if (source_it != store_.end()) {
      const auto& src_geo = std::get<Geo>(source_it->second.value);
      for (const auto& member : search_reply.array_value) {
        const auto member_it = src_geo.points.find(member);
        if (member_it != src_geo.points.end()) {
          auto inserted =
              new_geo.points.emplace(member_it->first, member_it->second);
          if (inserted.second) {
            AddMemberToCellBucket(new_geo, inserted.first->second.cell_key,
                                  inserted.first->first);
          }
        }
      }
    }

    if (new_geo.points.empty()) {
      store_.erase(destination);
      return Reply::Integer(0);
    }

    Entry entry;
    entry.value = std::move(new_geo);
    entry.expire_at = std::nullopt;
    store_[destination] = std::move(entry);
    return Reply::Integer(
        static_cast<long long>(search_reply.array_value.size()));
  });
}

}  // namespace valkey
