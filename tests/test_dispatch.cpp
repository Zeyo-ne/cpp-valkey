#include <gtest/gtest.h>

#include "test_utils.h"

TEST(Dispatch, CommandsAreCaseInsensitiveButKeysAreCaseSensitive) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"set", "Key", "up"}).ToDisplayString(), "OK");
  EXPECT_EQ(Exec(db, {"GET", "key"}).ToDisplayString(), "(nil)");
  EXPECT_EQ(Exec(db, {"GET", "Key"}).ToDisplayString(), "up");
}

TEST(Dispatch, UnknownCommandProducesError) {
  valkey::Database db;
  EXPECT_TRUE(Exec(db, {"UNKNOWN", "x"}).IsError());
}

TEST(Dispatch, GlobQuestionAndStar) {
  valkey::Database db;

  Exec(db, {"SET", "hello", "1"});
  Exec(db, {"SET", "heeeello", "2"});
  Exec(db, {"SET", "hllo", "3"});

  EXPECT_EQ(Exec(db, {"KEYS", "hel?o"}).ToDisplayString(), "hello");
  EXPECT_EQ(Exec(db, {"KEYS", "h*llo"}).ToDisplayString(),
            "heeeello hello hllo");
}
