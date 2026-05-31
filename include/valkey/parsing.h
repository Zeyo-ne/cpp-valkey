#ifndef VALKEY_PARSING_H
#define VALKEY_PARSING_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace valkey {

std::string ToUpper(std::string_view text);
std::vector<std::string> Tokenize(std::string_view line);
std::optional<long long> ParseLongLong(const std::string& text);
std::optional<double> ParseDouble(const std::string& text);
std::optional<std::size_t> ParseMemoryBytes(const std::string& text);

}  // namespace valkey

#endif
