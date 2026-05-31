#include <algorithm>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {
Reply Database::ExecuteType(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("type");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::SimpleString("none");
  }
  return Reply::SimpleString(TypeOf(it->second));
}

Reply Database::ExecuteDel(const std::vector<std::string>& args) {
  if (args.empty()) {
    return WrongArgCount("del");
  }

  return MutateWithMemoryCheck([&]() {
    long long removed = 0;
    for (const auto& key : args) {
      removed += static_cast<long long>(store_.erase(key));
    }
    return Reply::Integer(removed);
  });
}

Reply Database::ExecuteExists(const std::vector<std::string>& args) {
  if (args.empty()) {
    return WrongArgCount("exists");
  }

  long long existing = 0;
  for (const auto& key : args) {
    existing += static_cast<long long>(store_.contains(key));
  }
  return Reply::Integer(existing);
}

Reply Database::ExecuteKeys(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("keys");
  }

  const std::string& pattern = args[0];
  std::vector<std::string> out;
  out.reserve(store_.size());
  for (const auto& [key, _] : store_) {
    (void)_;
    if (GlobMatch(pattern, key)) {
      out.push_back(key);
    }
  }
  std::sort(out.begin(), out.end());
  return Reply::Array(std::move(out));
}

Reply Database::ExecuteFlushdb(const std::vector<std::string>& args) {
  if (!args.empty()) {
    return WrongArgCount("flushdb");
  }
  return MutateWithMemoryCheck([&]() {
    store_.clear();
    has_expiring_keys_ = false;
    next_expire_at_ = std::nullopt;
    return Reply::SimpleString("OK");
  });
}

Reply Database::ExecuteConfig(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("config");
  }

  const std::string subcommand = ToUpper(args[0]);
  const std::string option = ToUpper(args[1]);

  if (subcommand == "SET") {
    if (args.size() != 3) {
      return WrongArgCount("config set");
    }
    if (option != "MAXMEMORY") {
      return Reply::Error("unsupported CONFIG SET option");
    }
    const auto bytes_opt = ParseMemoryBytes(args[2]);
    if (!bytes_opt.has_value()) {
      return Reply::Error("invalid maxmemory value");
    }

    max_memory_bytes_ = *bytes_opt;
    return Reply::SimpleString("OK");
  }

  if (subcommand == "GET") {
    if (args.size() != 2) {
      return WrongArgCount("config get");
    }
    if (option != "MAXMEMORY") {
      return Reply::Error("unsupported CONFIG GET option");
    }
    return Reply::Integer(static_cast<long long>(max_memory_bytes_));
  }

  return Reply::Error("unsupported CONFIG subcommand");
}

Reply Database::ExecuteDbsize(const std::vector<std::string>& args) {
  if (!args.empty()) {
    return WrongArgCount("dbsize");
  }
  return Reply::Integer(static_cast<long long>(store_.size()));
}

Reply Database::ExecuteMemory(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("memory");
  }

  if (ToUpper(args[0]) != "USAGE") {
    return Reply::Error("unsupported MEMORY subcommand");
  }

  const auto it = store_.find(args[1]);
  if (it == store_.end()) {
    return Reply::Nil();
  }

  return Reply::Integer(
      static_cast<long long>(EstimateEntrySize(it->first, it->second)));
}

}  // namespace valkey
