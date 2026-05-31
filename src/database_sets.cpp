#include <algorithm>
#include <utility>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {
Reply Database::ExecuteSadd(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("sadd");
  }

  const std::string key = args[0];
  return MutateWithMemoryCheck([&]() {
    auto it = store_.find(key);
    if (it == store_.end()) {
      Entry entry;
      entry.value = Set{};
      entry.expire_at = std::nullopt;
      it = store_.emplace(key, std::move(entry)).first;
    }
    if (!std::holds_alternative<Set>(it->second.value)) {
      return WrongType();
    }

    auto& set = std::get<Set>(it->second.value);
    long long added = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
      added += static_cast<long long>(set.insert(args[i]).second);
    }
    return Reply::Integer(added);
  });
}

Reply Database::ExecuteSrem(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("srem");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<Set>(it->second.value)) {
    return WrongType();
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(args[0]);
    if (iter == store_.end()) {
      return Reply::Integer(0);
    }
    auto& set = std::get<Set>(iter->second.value);
    long long removed = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
      removed += static_cast<long long>(set.erase(args[i]));
    }
    if (set.empty()) {
      store_.erase(iter);
    }
    return Reply::Integer(removed);
  });
}

Reply Database::ExecuteSismember(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("sismember");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<Set>(it->second.value)) {
    return WrongType();
  }

  const auto& set = std::get<Set>(it->second.value);
  return Reply::Integer(set.contains(args[1]) ? 1 : 0);
}

Reply Database::ExecuteSmembers(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("smembers");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Array({});
  }
  if (!std::holds_alternative<Set>(it->second.value)) {
    return WrongType();
  }

  const auto& set = std::get<Set>(it->second.value);
  std::vector<std::string> members(set.begin(), set.end());
  std::sort(members.begin(), members.end());
  return Reply::Array(std::move(members));
}

Reply Database::ExecuteScard(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("scard");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<Set>(it->second.value)) {
    return WrongType();
  }

  return Reply::Integer(
      static_cast<long long>(std::get<Set>(it->second.value).size()));
}

Reply Database::ExecuteSunion(const std::vector<std::string>& args) {
  if (args.empty()) {
    return WrongArgCount("sunion");
  }

  if (sunion_cache_.valid && sunion_cache_.epoch == mutation_epoch_ &&
      sunion_cache_.keys == args) {
    return Reply::Array(sunion_cache_.result);
  }

  Set united;
  for (const auto& key : args) {
    const auto it = store_.find(key);
    if (it == store_.end()) {
      continue;
    }
    if (!std::holds_alternative<Set>(it->second.value)) {
      return WrongType();
    }
    const auto& set = std::get<Set>(it->second.value);
    united.insert(set.begin(), set.end());
  }

  std::vector<std::string> out(united.begin(), united.end());
  std::sort(out.begin(), out.end());
  sunion_cache_.valid = true;
  sunion_cache_.epoch = mutation_epoch_;
  sunion_cache_.keys = args;
  sunion_cache_.result = std::move(out);
  return Reply::Array(sunion_cache_.result);
}

Reply Database::ExecuteSinter(const std::vector<std::string>& args) {
  if (args.empty()) {
    return WrongArgCount("sinter");
  }

  if (sinter_cache_.valid && sinter_cache_.epoch == mutation_epoch_ &&
      sinter_cache_.keys == args) {
    return Reply::Array(sinter_cache_.result);
  }

  bool initialized = false;
  Set intersection;
  for (const auto& key : args) {
    const auto it = store_.find(key);
    if (it == store_.end()) {
      sinter_cache_.valid = true;
      sinter_cache_.epoch = mutation_epoch_;
      sinter_cache_.keys = args;
      sinter_cache_.result.clear();
      return Reply::Array({});
    }
    if (!std::holds_alternative<Set>(it->second.value)) {
      return WrongType();
    }
    const auto& set = std::get<Set>(it->second.value);
    if (!initialized) {
      intersection = set;
      initialized = true;
      continue;
    }

    for (auto member_it = intersection.begin();
         member_it != intersection.end();) {
      if (!set.contains(*member_it)) {
        member_it = intersection.erase(member_it);
      } else {
        ++member_it;
      }
    }
  }

  std::vector<std::string> out(intersection.begin(), intersection.end());
  std::sort(out.begin(), out.end());
  sinter_cache_.valid = true;
  sinter_cache_.epoch = mutation_epoch_;
  sinter_cache_.keys = args;
  sinter_cache_.result = std::move(out);
  return Reply::Array(sinter_cache_.result);
}

Reply Database::ExecuteSdiff(const std::vector<std::string>& args) {
  if (args.empty()) {
    return WrongArgCount("sdiff");
  }

  if (sdiff_cache_.valid && sdiff_cache_.epoch == mutation_epoch_ &&
      sdiff_cache_.keys == args) {
    return Reply::Array(sdiff_cache_.result);
  }

  const auto first_it = store_.find(args[0]);
  if (first_it == store_.end()) {
    sdiff_cache_.valid = true;
    sdiff_cache_.epoch = mutation_epoch_;
    sdiff_cache_.keys = args;
    sdiff_cache_.result.clear();
    return Reply::Array({});
  }
  if (!std::holds_alternative<Set>(first_it->second.value)) {
    return WrongType();
  }

  Set diff = std::get<Set>(first_it->second.value);
  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto it = store_.find(args[i]);
    if (it == store_.end()) {
      continue;
    }
    if (!std::holds_alternative<Set>(it->second.value)) {
      return WrongType();
    }
    const auto& set = std::get<Set>(it->second.value);
    for (const auto& member : set) {
      diff.erase(member);
    }
  }

  std::vector<std::string> out(diff.begin(), diff.end());
  std::sort(out.begin(), out.end());
  sdiff_cache_.valid = true;
  sdiff_cache_.epoch = mutation_epoch_;
  sdiff_cache_.keys = args;
  sdiff_cache_.result = std::move(out);
  return Reply::Array(sdiff_cache_.result);
}

Reply Database::ExecuteSmove(const std::vector<std::string>& args) {
  if (args.size() != 3) {
    return WrongArgCount("smove");
  }

  const std::string source = args[0];
  const std::string destination = args[1];
  const std::string member = args[2];

  const auto source_it = store_.find(source);
  if (source_it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<Set>(source_it->second.value)) {
    return WrongType();
  }
  const auto destination_it = store_.find(destination);
  if (destination_it != store_.end() &&
      !std::holds_alternative<Set>(destination_it->second.value)) {
    return WrongType();
  }

  return MutateWithMemoryCheck([&]() {
    auto src_it = store_.find(source);
    if (src_it == store_.end()) {
      return Reply::Integer(0);
    }
    auto& src_set = std::get<Set>(src_it->second.value);
    if (!src_set.contains(member)) {
      return Reply::Integer(0);
    }

    auto dst_it = store_.find(destination);
    if (dst_it == store_.end()) {
      Entry entry;
      entry.value = Set{};
      entry.expire_at = std::nullopt;
      dst_it = store_.emplace(destination, std::move(entry)).first;
    }

    auto& dst_set = std::get<Set>(dst_it->second.value);
    src_set.erase(member);
    dst_set.insert(member);
    if (src_set.empty()) {
      store_.erase(src_it);
    }
    return Reply::Integer(1);
  });
}

}  // namespace valkey
