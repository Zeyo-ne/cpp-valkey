#include <algorithm>
#include <utility>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {
Database::Database(std::size_t max_memory_bytes)
    : max_memory_bytes_(max_memory_bytes), used_memory_bytes_(0) {}

Reply Database::Execute(const std::vector<std::string>& command) {
  if (command.empty()) {
    return Reply::Nil();
  }

  PurgeExpiredAll();

  std::vector<std::string> args(command.begin() + 1, command.end());
  switch (ParseCommand(command[0])) {
    case CommandKind::kSet:
      return ExecuteSet(args);
    case CommandKind::kGet:
      return ExecuteGet(args);
    case CommandKind::kStrlen:
      return ExecuteStrlen(args);
    case CommandKind::kAppend:
      return ExecuteAppend(args);
    case CommandKind::kExpire:
      return ExecuteExpire(args);
    case CommandKind::kTtl:
      return ExecuteTtl(args);

    case CommandKind::kLpush:
      return ExecuteLpush(args);
    case CommandKind::kRpush:
      return ExecuteRpush(args);
    case CommandKind::kLpop:
      return ExecuteLpop(args);
    case CommandKind::kRpop:
      return ExecuteRpop(args);
    case CommandKind::kLlen:
      return ExecuteLlen(args);
    case CommandKind::kLrange:
      return ExecuteLrange(args);
    case CommandKind::kLindex:
      return ExecuteLindex(args);
    case CommandKind::kLset:
      return ExecuteLset(args);
    case CommandKind::kLinsert:
      return ExecuteLinsert(args);

    case CommandKind::kSadd:
      return ExecuteSadd(args);
    case CommandKind::kSrem:
      return ExecuteSrem(args);
    case CommandKind::kSismember:
      return ExecuteSismember(args);
    case CommandKind::kSmembers:
      return ExecuteSmembers(args);
    case CommandKind::kScard:
      return ExecuteScard(args);
    case CommandKind::kSunion:
      return ExecuteSunion(args);
    case CommandKind::kSinter:
      return ExecuteSinter(args);
    case CommandKind::kSdiff:
      return ExecuteSdiff(args);
    case CommandKind::kSmove:
      return ExecuteSmove(args);

    case CommandKind::kGeoadd:
      return ExecuteGeoadd(args);
    case CommandKind::kGeopos:
      return ExecuteGeopos(args);
    case CommandKind::kGeodist:
      return ExecuteGeodist(args);
    case CommandKind::kGeosearch:
      return ExecuteGeosearch(args);
    case CommandKind::kGeosearchstore:
      return ExecuteGeosearchstore(args);

    case CommandKind::kType:
      return ExecuteType(args);
    case CommandKind::kDel:
      return ExecuteDel(args);
    case CommandKind::kExists:
      return ExecuteExists(args);
    case CommandKind::kKeys:
      return ExecuteKeys(args);
    case CommandKind::kFlushdb:
      return ExecuteFlushdb(args);
    case CommandKind::kConfig:
      return ExecuteConfig(args);
    case CommandKind::kDbsize:
      return ExecuteDbsize(args);
    case CommandKind::kMemory:
      return ExecuteMemory(args);
    case CommandKind::kUnknown:
      return Reply::Error("unknown command '" + command[0] + "'");
  }
  return Reply::Error("unknown command '" + command[0] + "'");
}

void Database::SetMaxMemory(std::size_t bytes) { max_memory_bytes_ = bytes; }

std::size_t Database::GetMaxMemory() const { return max_memory_bytes_; }

std::size_t Database::GetUsedMemory() {
  PurgeExpiredAll();
  RecalculateUsedMemory();
  return used_memory_bytes_;
}

void Database::Flush() {
  store_.clear();
  used_memory_bytes_ = 0;
  has_expiring_keys_ = false;
  next_expire_at_ = std::nullopt;
  ++mutation_epoch_;
}

std::string Database::TypeOf(const Entry& entry) const {
  if (std::holds_alternative<std::string>(entry.value)) {
    return "string";
  }
  if (std::holds_alternative<List>(entry.value)) {
    return "list";
  }
  if (std::holds_alternative<Set>(entry.value)) {
    return "set";
  }
  return "zset";
}

bool Database::PurgeIfExpired(const std::string& key) {
  const auto it = store_.find(key);
  if (it == store_.end()) {
    return false;
  }
  if (!it->second.expire_at.has_value()) {
    return false;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now >= *(it->second.expire_at)) {
    store_.erase(it);
    RecalculateUsedMemory();
    ++mutation_epoch_;
    return true;
  }
  return false;
}

void Database::PurgeExpiredAll() {
  if (!has_expiring_keys_) {
    return;
  }

  const auto now = std::chrono::steady_clock::now();
  if (next_expire_at_.has_value() && now < *next_expire_at_) {
    return;
  }

  bool deleted_any = false;
  bool still_has_expiring_keys = false;
  std::optional<std::chrono::steady_clock::time_point> nearest_expire_at;
  for (auto it = store_.begin(); it != store_.end();) {
    if (!it->second.expire_at.has_value()) {
      ++it;
      continue;
    }

    if (now >= *(it->second.expire_at)) {
      it = store_.erase(it);
      deleted_any = true;
    } else {
      still_has_expiring_keys = true;
      if (!nearest_expire_at.has_value() ||
          *(it->second.expire_at) < *nearest_expire_at) {
        nearest_expire_at = *(it->second.expire_at);
      }
      ++it;
    }
  }
  has_expiring_keys_ = still_has_expiring_keys;
  next_expire_at_ = nearest_expire_at;

  if (deleted_any) {
    RecalculateUsedMemory();
    ++mutation_epoch_;
  }
}

std::size_t Database::EstimateValueSize(const Value& value) const {
  if (const auto* string_value = std::get_if<std::string>(&value)) {
    return kStringOverhead + string_value->size();
  }
  if (const auto* list_value = std::get_if<List>(&value)) {
    std::size_t total = kListOverhead;
    for (const auto& item : *list_value) {
      total += kStringOverhead + item.size();
    }
    return total;
  }
  if (const auto* set_value = std::get_if<Set>(&value)) {
    std::size_t total = kSetOverhead;
    for (const auto& item : *set_value) {
      total += kStringOverhead + item.size();
    }
    return total;
  }
  const auto& geo_value = std::get<Geo>(value);
  std::size_t total = kGeoOverhead;
  for (const auto& [member, _] : geo_value.points) {
    (void)_;
    total += kStringOverhead + member.size() + sizeof(double) * 5;
  }
  total += geo_value.cells.size() * (sizeof(std::int64_t) + kListOverhead);
  for (const auto& [_, bucket] : geo_value.cells) {
    for (const auto& member : bucket) {
      total += kStringOverhead + member.size();
    }
  }
  return total;
}

std::size_t Database::EstimateEntrySize(const std::string& key,
                                        const Entry& entry) const {
  std::size_t total =
      kEntryOverhead + key.size() + EstimateValueSize(entry.value);
  if (entry.expire_at.has_value()) {
    total += sizeof(std::chrono::steady_clock::time_point);
  }
  return total;
}

void Database::RecalculateUsedMemory() {
  std::size_t total = 0;
  for (const auto& [key, entry] : store_) {
    total += EstimateEntrySize(key, entry);
  }
  used_memory_bytes_ = total;
}

Reply Database::WrongArgCount(const std::string& command) const {
  return Reply::Error("wrong number of arguments for '" + command +
                      "' command");
}

Reply Database::WrongType() const {
  return Reply::Error(
      "WRONGTYPE Operation against a key holding the wrong kind of value");
}

}  // namespace valkey
