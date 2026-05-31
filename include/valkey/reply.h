#ifndef VALKEY_REPLY_H
#define VALKEY_REPLY_H

#include <string>
#include <vector>

namespace valkey {

enum class ReplyType {
  kSimpleString,
  kBulkString,
  kInteger,
  kArray,
  kNil,
  kError,
};

struct Reply {
  ReplyType type = ReplyType::kSimpleString;
  std::string string_value;
  long long integer_value = 0;
  std::vector<std::string> array_value;

  static Reply SimpleString(std::string value);
  static Reply BulkString(std::string value);
  static Reply Integer(long long value);
  static Reply Array(std::vector<std::string> value);
  static Reply Nil();
  static Reply Error(std::string value);

  bool IsError() const;
  std::string ToDisplayString() const;
};

}  // namespace valkey

#endif
