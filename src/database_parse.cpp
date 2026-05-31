#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>

#include "valkey/database.h"

namespace valkey {
std::string ToUpper(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return out;
}

std::vector<std::string> Tokenize(std::string_view line) {
  std::vector<std::string> tokens;
  std::string current;

  bool in_quotes = false;
  bool token_started = false;
  char quote_char = 0;

  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (in_quotes) {
      if (c == '\\' && i + 1 < line.size()) {
        current.push_back(line[++i]);
        continue;
      }
      if (c == quote_char) {
        in_quotes = false;
        continue;
      }
      current.push_back(c);
      continue;
    }

    if (c == '"' || c == '\'') {
      in_quotes = true;
      token_started = true;
      quote_char = c;
      continue;
    }

    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      if (token_started) {
        tokens.push_back(std::move(current));
        current.clear();
        token_started = false;
      }
      continue;
    }

    if (c == '\\' && i + 1 < line.size()) {
      token_started = true;
      current.push_back(line[++i]);
      continue;
    }

    token_started = true;
    current.push_back(c);
  }

  if (token_started) {
    tokens.push_back(std::move(current));
  }
  return tokens;
}

std::optional<long long> ParseLongLong(const std::string& text) {
  try {
    std::size_t index = 0;
    const long long value = std::stoll(text, &index, 10);
    if (index != text.size()) {
      return std::nullopt;
    }
    return value;
  } catch (...) {
    return std::nullopt;
  }
}

std::optional<double> ParseDouble(const std::string& text) {
  try {
    std::size_t index = 0;
    const double value = std::stod(text, &index);
    if (index != text.size()) {
      return std::nullopt;
    }
    return value;
  } catch (...) {
    return std::nullopt;
  }
}

std::optional<std::size_t> ParseMemoryBytes(const std::string& text) {
  if (text.empty()) {
    return std::nullopt;
  }

  std::string lower = text;
  std::transform(
      lower.begin(), lower.end(), lower.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  std::size_t split = 0;
  while (split < lower.size() &&
         std::isdigit(static_cast<unsigned char>(lower[split])) != 0) {
    ++split;
  }
  if (split == 0) {
    return std::nullopt;
  }

  const std::string number_part = lower.substr(0, split);
  const std::string suffix = lower.substr(split);

  std::size_t multiplier = 1;
  if (suffix.empty() || suffix == "b") {
    multiplier = 1;
  } else if (suffix == "kb") {
    multiplier = 1024ULL;
  } else if (suffix == "mb") {
    multiplier = 1024ULL * 1024ULL;
  } else if (suffix == "gb") {
    multiplier = 1024ULL * 1024ULL * 1024ULL;
  } else {
    return std::nullopt;
  }

  auto value_opt = ParseLongLong(number_part);
  if (!value_opt.has_value() || *value_opt < 0) {
    return std::nullopt;
  }

  const unsigned long long value = static_cast<unsigned long long>(*value_opt);
  if (value > std::numeric_limits<std::size_t>::max() / multiplier) {
    return std::nullopt;
  }

  return static_cast<std::size_t>(value * multiplier);
}

}  // namespace valkey
