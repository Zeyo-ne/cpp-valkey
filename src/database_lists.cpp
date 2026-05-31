#include <algorithm>
#include <utility>

#include "valkey/database.h"
#include "valkey/internal/database_internal.h"

namespace valkey {
Reply Database::ExecuteLpush(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("lpush");
  }

  const std::string key = args[0];
  return MutateWithMemoryCheck([&]() {
    auto it = store_.find(key);
    if (it == store_.end()) {
      Entry entry;
      entry.value = List{};
      entry.expire_at = std::nullopt;
      it = store_.emplace(key, std::move(entry)).first;
    }
    if (!std::holds_alternative<List>(it->second.value)) {
      return WrongType();
    }
    auto& list = std::get<List>(it->second.value);
    for (std::size_t i = 1; i < args.size(); ++i) {
      list.push_front(args[i]);
    }
    return Reply::Integer(static_cast<long long>(list.size()));
  });
}

Reply Database::ExecuteRpush(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    return WrongArgCount("rpush");
  }

  const std::string key = args[0];
  return MutateWithMemoryCheck([&]() {
    auto it = store_.find(key);
    if (it == store_.end()) {
      Entry entry;
      entry.value = List{};
      entry.expire_at = std::nullopt;
      it = store_.emplace(key, std::move(entry)).first;
    }
    if (!std::holds_alternative<List>(it->second.value)) {
      return WrongType();
    }
    auto& list = std::get<List>(it->second.value);
    for (std::size_t i = 1; i < args.size(); ++i) {
      list.push_back(args[i]);
    }
    return Reply::Integer(static_cast<long long>(list.size()));
  });
}

Reply Database::ExecuteLpop(const std::vector<std::string>& args) {
  if (args.empty() || args.size() > 2) {
    return WrongArgCount("lpop");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    if (args.size() == 1) {
      return Reply::Nil();
    }
    return Reply::Array({});
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }

  long long count = 1;
  if (args.size() == 2) {
    auto count_opt = ParseLongLong(args[1]);
    if (!count_opt.has_value()) {
      return Reply::Error("value is not an integer or out of range");
    }
    count = *count_opt;
    if (count <= 0) {
      return Reply::Error("count should be greater than 0");
    }
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(args[0]);
    if (iter == store_.end()) {
      return args.size() == 1 ? Reply::Nil() : Reply::Array({});
    }
    auto& list = std::get<List>(iter->second.value);

    if (args.size() == 1) {
      if (list.empty()) {
        return Reply::Nil();
      }
      const std::string value = list.front();
      list.pop_front();
      if (list.empty()) {
        store_.erase(iter);
      }
      return Reply::BulkString(value);
    }

    std::vector<std::string> out;
    while (count-- > 0 && !list.empty()) {
      out.push_back(list.front());
      list.pop_front();
    }
    if (list.empty()) {
      store_.erase(iter);
    }
    return Reply::Array(std::move(out));
  });
}

Reply Database::ExecuteRpop(const std::vector<std::string>& args) {
  if (args.empty() || args.size() > 2) {
    return WrongArgCount("rpop");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    if (args.size() == 1) {
      return Reply::Nil();
    }
    return Reply::Array({});
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }

  long long count = 1;
  if (args.size() == 2) {
    auto count_opt = ParseLongLong(args[1]);
    if (!count_opt.has_value()) {
      return Reply::Error("value is not an integer or out of range");
    }
    count = *count_opt;
    if (count <= 0) {
      return Reply::Error("count should be greater than 0");
    }
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(args[0]);
    if (iter == store_.end()) {
      return args.size() == 1 ? Reply::Nil() : Reply::Array({});
    }
    auto& list = std::get<List>(iter->second.value);

    if (args.size() == 1) {
      if (list.empty()) {
        return Reply::Nil();
      }
      const std::string value = list.back();
      list.pop_back();
      if (list.empty()) {
        store_.erase(iter);
      }
      return Reply::BulkString(value);
    }

    std::vector<std::string> out;
    while (count-- > 0 && !list.empty()) {
      out.push_back(list.back());
      list.pop_back();
    }
    if (list.empty()) {
      store_.erase(iter);
    }
    return Reply::Array(std::move(out));
  });
}

Reply Database::ExecuteLlen(const std::vector<std::string>& args) {
  if (args.size() != 1) {
    return WrongArgCount("llen");
  }
  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }
  return Reply::Integer(
      static_cast<long long>(std::get<List>(it->second.value).size()));
}

Reply Database::ExecuteLrange(const std::vector<std::string>& args) {
  if (args.size() != 3) {
    return WrongArgCount("lrange");
  }
  auto start_opt = ParseLongLong(args[1]);
  auto stop_opt = ParseLongLong(args[2]);
  if (!start_opt.has_value() || !stop_opt.has_value()) {
    return Reply::Error("value is not an integer or out of range");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Array({});
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }

  const auto& list = std::get<List>(it->second.value);
  const long long size = static_cast<long long>(list.size());
  if (size == 0) {
    return Reply::Array({});
  }

  long long start = NormalizeIndex(*start_opt, size);
  long long stop = NormalizeIndex(*stop_opt, size);

  if (start < 0) {
    start = 0;
  }
  if (stop < 0) {
    return Reply::Array({});
  }
  if (start >= size) {
    return Reply::Array({});
  }
  if (stop >= size) {
    stop = size - 1;
  }
  if (start > stop) {
    return Reply::Array({});
  }

  std::vector<std::string> out;
  out.reserve(static_cast<std::size_t>(stop - start + 1));
  for (long long i = start; i <= stop; ++i) {
    out.push_back(list[static_cast<std::size_t>(i)]);
  }
  return Reply::Array(std::move(out));
}

Reply Database::ExecuteLindex(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return WrongArgCount("lindex");
  }
  auto index_opt = ParseLongLong(args[1]);
  if (!index_opt.has_value()) {
    return Reply::Error("value is not an integer or out of range");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Nil();
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }
  const auto& list = std::get<List>(it->second.value);
  const long long size = static_cast<long long>(list.size());
  long long index = NormalizeIndex(*index_opt, size);
  if (index < 0 || index >= size) {
    return Reply::Nil();
  }
  return Reply::BulkString(list[static_cast<std::size_t>(index)]);
}

Reply Database::ExecuteLset(const std::vector<std::string>& args) {
  if (args.size() != 3) {
    return WrongArgCount("lset");
  }
  auto index_opt = ParseLongLong(args[1]);
  if (!index_opt.has_value()) {
    return Reply::Error("value is not an integer or out of range");
  }

  const auto it = store_.find(args[0]);
  if (it == store_.end()) {
    return Reply::Error("no such key");
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(args[0]);
    auto& list = std::get<List>(iter->second.value);
    const long long size = static_cast<long long>(list.size());
    long long index = NormalizeIndex(*index_opt, size);
    if (index < 0 || index >= size) {
      return Reply::Error("index out of range");
    }
    list[static_cast<std::size_t>(index)] = args[2];
    return Reply::SimpleString("OK");
  });
}

Reply Database::ExecuteLinsert(const std::vector<std::string>& args) {
  if (args.size() != 4) {
    return WrongArgCount("linsert");
  }

  const std::string key = args[0];
  const std::string place = ToUpper(args[1]);
  const std::string pivot = args[2];
  const std::string value = args[3];

  if (place != "BEFORE" && place != "AFTER") {
    return Reply::Error("syntax error");
  }

  const auto it = store_.find(key);
  if (it == store_.end()) {
    return Reply::Integer(0);
  }
  if (!std::holds_alternative<List>(it->second.value)) {
    return WrongType();
  }

  return MutateWithMemoryCheck([&]() {
    auto iter = store_.find(key);
    auto& list = std::get<List>(iter->second.value);

    const auto found = std::find(list.begin(), list.end(), pivot);
    if (found == list.end()) {
      return Reply::Integer(-1);
    }
    if (place == "BEFORE") {
      list.insert(found, value);
    } else {
      list.insert(std::next(found), value);
    }
    return Reply::Integer(static_cast<long long>(list.size()));
  });
}

}  // namespace valkey
