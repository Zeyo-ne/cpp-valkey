#include <gtest/gtest.h>

#include "valkey/parsing.h"

TEST(Parsers, ParseMemoryBytesValidUnits) {
  const auto mb = valkey::ParseMemoryBytes("64mb");
  ASSERT_TRUE(mb.has_value());
  EXPECT_EQ(*mb, 64ULL * 1024ULL * 1024ULL);

  const auto plain = valkey::ParseMemoryBytes("1024");
  ASSERT_TRUE(plain.has_value());
  EXPECT_EQ(*plain, 1024ULL);

  const auto gb = valkey::ParseMemoryBytes("2gb");
  ASSERT_TRUE(gb.has_value());
  EXPECT_EQ(*gb, 2ULL * 1024ULL * 1024ULL * 1024ULL);
}

TEST(Parsers, ParseMemoryBytesRejectsInvalidValues) {
  EXPECT_FALSE(valkey::ParseMemoryBytes("12xb").has_value());
  EXPECT_FALSE(valkey::ParseMemoryBytes("-1mb").has_value());
  EXPECT_FALSE(valkey::ParseMemoryBytes("").has_value());
}

TEST(Parsers, TokenizeHandlesQuotesAndEscapes) {
  const auto tokens1 = valkey::Tokenize("SET key \"hello world\"");
  ASSERT_EQ(tokens1.size(), 3U);
  EXPECT_EQ(tokens1[2], "hello world");

  const auto tokens2 = valkey::Tokenize("SET key \"hello \\\"there\\\"\"");
  ASSERT_EQ(tokens2.size(), 3U);
  EXPECT_EQ(tokens2[2], "hello \"there\"");
}
