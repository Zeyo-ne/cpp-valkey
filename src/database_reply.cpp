#include <sstream>
#include <utility>

#include "valkey/database.h"

namespace valkey {
Reply Reply::SimpleString(std::string value) {
  Reply reply;
  reply.type = ReplyType::kSimpleString;
  reply.string_value = std::move(value);
  return reply;
}

Reply Reply::BulkString(std::string value) {
  Reply reply;
  reply.type = ReplyType::kBulkString;
  reply.string_value = std::move(value);
  return reply;
}

Reply Reply::Integer(long long value) {
  Reply reply;
  reply.type = ReplyType::kInteger;
  reply.integer_value = value;
  return reply;
}

Reply Reply::Array(std::vector<std::string> value) {
  Reply reply;
  reply.type = ReplyType::kArray;
  reply.array_value = std::move(value);
  return reply;
}

Reply Reply::Nil() {
  Reply reply;
  reply.type = ReplyType::kNil;
  return reply;
}

Reply Reply::Error(std::string value) {
  Reply reply;
  reply.type = ReplyType::kError;
  reply.string_value = std::move(value);
  return reply;
}

bool Reply::IsError() const { return type == ReplyType::kError; }

std::string Reply::ToDisplayString() const {
  switch (type) {
    case ReplyType::kSimpleString:
    case ReplyType::kBulkString:
      return string_value;
    case ReplyType::kInteger:
      return std::to_string(integer_value);
    case ReplyType::kArray: {
      if (array_value.empty()) {
        return "(empty)";
      }
      std::ostringstream out;
      for (std::size_t i = 0; i < array_value.size(); ++i) {
        if (i != 0) {
          out << ' ';
        }
        out << array_value[i];
      }
      return out.str();
    }
    case ReplyType::kNil:
      return "(nil)";
    case ReplyType::kError:
      return "(error) " + string_value;
  }
  return "(error) internal";
}

}  // namespace valkey
