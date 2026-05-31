#include <algorithm>
#include <chrono>
#include <utility>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {
Reply Database::ExecuteSet(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("set");
  }
  const std::string key = args[0];
  const std::string value = args[1];

  return MutateWithMemoryCheck([&]() {
    Entry entry;
    entry.value = value;
    entry.expire_at = std::nullopt;
    store_[key] = std::move(entry);
    return Reply::SimpleString("OK");
  });
}

Reply Database::ExecuteGet(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("get");
  }
  const std::string& key = args[0];
  const auto it = store_.find(key);
  if (it == store_.end()) {
    return Reply::Nil();
  }
  if (!std::holds_alternative<std::string>(it->second.value)) {
    return WrongType();
  }
  return Reply::BulkString(std::get<std::string>(it->second.value));
}

Reply Database::ExecuteStrlen(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("strlen");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<std::string>(it->second.value)) {
    return WrongType();
  }
  return Reply::Integer(
      static_cast<long long>(std::get<std::string>(it->second.value).size()));
}

Reply Database::ExecuteAppend(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("append");
  }
  const std::string key = args[0];
  const std::string value = args[1];

  return MutateWithMemoryCheck([&]() {
    auto it = store_.find(key);
    if (it == store_.end()) {
      Entry entry;
      entry.value = value;
      entry.expire_at = std::nullopt;
      store_[key] = std::move(entry);
      return Reply::Integer(static_cast<long long>(value.size()));
    }
    if (!std::holds_alternative<std::string>(it->second.value)) {
      return WrongType();
    }
    auto& text = std::get<std::string>(it->second.value);
    text += value;
    return Reply::Integer(static_cast<long long>(text.size()));
  });
}

Reply Database::ExecuteExpire(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("expire");
  }
  auto seconds_opt = ParseLongLong(args[1]);
  if (!seconds_opt.has_value()) {
    return Reply::Error("value is not an integer or out of range");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }

  const long long seconds = *seconds_opt;
  if (seconds <= 0) {
    return MutateWithMemoryCheck([&]() {
      store_.erase(args[0]);
      return Reply::Integer(1);
    });
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(args[0]);
    if (iter == store_.end()) {
      return Reply::Integer(0);
    }
    const auto expire_at =
        std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    iter->second.expire_at = expire_at;
    has_expiring_keys_ = true;
    if (!next_expire_at_.has_value() || expire_at < *next_expire_at_) {
      next_expire_at_ = expire_at;
    }
    return Reply::Integer(1);
  });
}

Reply Database::ExecuteTtl(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("ttl");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(-2);
  }
  if (!it->second.expire_at.has_value()) {
    return Reply::Integer(-1);
  }

  const auto now = std::chrono::steady_clock::now();
  const auto expire_at = *(it->second.expire_at);
  if (now >= expire_at) {
    return MutateWithMemoryCheck([&]() {
      store_.erase(args[0]);
      return Reply::Integer(-2);
    });
  }

  const auto remaining =
      std::chrono::duration_cast<std::chrono::seconds>(expire_at - now).count();
  return Reply::Integer(std::max<long long>(remaining, 0));
}

}  // namespace valkey
