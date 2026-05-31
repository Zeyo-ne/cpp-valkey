#ifndef VALKEY_DATABASE_H
#define VALKEY_DATABASE_H

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "valkey/parsing.h"
#include "valkey/reply.h"

namespace valkey {

class Database {
 public:
  explicit Database(std::size_t max_memory_bytes = 0);

  Reply Execute(const std::vector<std::string>& command);

  void SetMaxMemory(std::size_t bytes);
  std::size_t GetMaxMemory() const;
  std::size_t GetUsedMemory();
  void Flush();

 private:
  struct GeoPoint {
    double lon = 0.0;
    double lat = 0.0;
    double lon_rad = 0.0;
    double lat_rad = 0.0;
    double cos_lat = 1.0;
    std::int64_t cell_key = 0;
  };

  struct Geo {
    std::unordered_map<std::string, GeoPoint> points;
    std::unordered_map<std::int64_t, std::vector<std::string>> cells;
  };

  using List = std::deque<std::string>;
  using Set = std::unordered_set<std::string>;
  using Value = std::variant<std::string, List, Set, Geo>;

  struct Entry {
    Value value;
    std::optional<std::chrono::steady_clock::time_point> expire_at;
  };

  struct SetAlgebraCache {
    bool valid = false;
    std::size_t epoch = 0;
    std::vector<std::string> keys;
    std::vector<std::string> result;
  };

  std::unordered_map<std::string, Entry> store_;
  std::size_t max_memory_bytes_ = 0;
  std::size_t used_memory_bytes_ = 0;
  bool has_expiring_keys_ = false;
  std::optional<std::chrono::steady_clock::time_point> next_expire_at_;
  std::size_t mutation_epoch_ = 0;
  SetAlgebraCache sunion_cache_;
  SetAlgebraCache sinter_cache_;
  SetAlgebraCache sdiff_cache_;
  SetAlgebraCache geosearch_cache_;

  static constexpr std::size_t kEntryOverhead = 64;
  static constexpr std::size_t kStringOverhead = 32;
  static constexpr std::size_t kListOverhead = 56;
  static constexpr std::size_t kSetOverhead = 72;
  static constexpr std::size_t kGeoOverhead = 96;

  std::string TypeOf(const Entry& entry) const;

  bool PurgeIfExpired(const std::string& key);
  void PurgeExpiredAll();

  std::size_t EstimateEntrySize(const std::string& key,
                                const Entry& entry) const;
  std::size_t EstimateValueSize(const Value& value) const;
  void RecalculateUsedMemory();

  Reply WrongArgCount(const std::string& command) const;
  Reply WrongType() const;

  Reply ExecuteSet(const std::vector<std::string>& args);
  Reply ExecuteGet(const std::vector<std::string>& args);
  Reply ExecuteStrlen(const std::vector<std::string>& args);
  Reply ExecuteAppend(const std::vector<std::string>& args);
  Reply ExecuteExpire(const std::vector<std::string>& args);
  Reply ExecuteTtl(const std::vector<std::string>& args);

  Reply ExecuteLpush(const std::vector<std::string>& args);
  Reply ExecuteRpush(const std::vector<std::string>& args);
  Reply ExecuteLpop(const std::vector<std::string>& args);
  Reply ExecuteRpop(const std::vector<std::string>& args);
  Reply ExecuteLlen(const std::vector<std::string>& args);
  Reply ExecuteLrange(const std::vector<std::string>& args);
  Reply ExecuteLindex(const std::vector<std::string>& args);
  Reply ExecuteLset(const std::vector<std::string>& args);
  Reply ExecuteLinsert(const std::vector<std::string>& args);

  Reply ExecuteSadd(const std::vector<std::string>& args);
  Reply ExecuteSrem(const std::vector<std::string>& args);
  Reply ExecuteSismember(const std::vector<std::string>& args);
  Reply ExecuteSmembers(const std::vector<std::string>& args);
  Reply ExecuteScard(const std::vector<std::string>& args);
  Reply ExecuteSunion(const std::vector<std::string>& args);
  Reply ExecuteSinter(const std::vector<std::string>& args);
  Reply ExecuteSdiff(const std::vector<std::string>& args);
  Reply ExecuteSmove(const std::vector<std::string>& args);

  Reply ExecuteGeoadd(const std::vector<std::string>& args);
  Reply ExecuteGeopos(const std::vector<std::string>& args);
  Reply ExecuteGeodist(const std::vector<std::string>& args);
  Reply ExecuteGeosearch(const std::vector<std::string>& args);
  Reply ExecuteGeosearchstore(const std::vector<std::string>& args);

  Reply ExecuteType(const std::vector<std::string>& args);
  Reply ExecuteDel(const std::vector<std::string>& args);
  Reply ExecuteExists(const std::vector<std::string>& args);
  Reply ExecuteKeys(const std::vector<std::string>& args);
  Reply ExecuteFlushdb(const std::vector<std::string>& args);
  Reply ExecuteConfig(const std::vector<std::string>& args);
  Reply ExecuteDbsize(const std::vector<std::string>& args);
  Reply ExecuteMemory(const std::vector<std::string>& args);

  template <typename Mutator>
  Reply MutateWithMemoryCheck(Mutator mutator);
};

template <typename Mutator>
Reply Database::MutateWithMemoryCheck(Mutator mutator) {
  PurgeExpiredAll();

  if (max_memory_bytes_ == 0) {
    Reply reply = mutator();
    if (!reply.IsError()) {
      ++mutation_epoch_;
    }
    return reply;
  }

  RecalculateUsedMemory();

  auto snapshot = store_;
  const std::size_t before = used_memory_bytes_;
  const bool had_expiring_keys = has_expiring_keys_;
  const auto previous_next_expire_at = next_expire_at_;

  Reply reply = mutator();
  if (reply.IsError()) {
    store_ = std::move(snapshot);
    used_memory_bytes_ = before;
    has_expiring_keys_ = had_expiring_keys;
    next_expire_at_ = previous_next_expire_at;
    return reply;
  }

  RecalculateUsedMemory();

  const bool has_limit = max_memory_bytes_ != 0;
  const bool exceeded_limit =
      has_limit && used_memory_bytes_ > max_memory_bytes_;
  const bool increased_usage = used_memory_bytes_ > before;

  if (exceeded_limit && increased_usage) {
    store_ = std::move(snapshot);
    used_memory_bytes_ = before;
    has_expiring_keys_ = had_expiring_keys;
    next_expire_at_ = previous_next_expire_at;
    return Reply::Error(
        "OOM command not allowed when used memory > 'maxmemory'");
  }

  ++mutation_epoch_;
  return reply;
}

#endif
}
