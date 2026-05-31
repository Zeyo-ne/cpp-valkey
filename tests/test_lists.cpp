#include <gtest/gtest.h>

#include "test_utils.h"

TEST(Lists, PushAndRange) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"RPUSH", "nums", "1", "2", "3"}).integer_value, 3);
  EXPECT_EQ(Exec(db, {"LPUSH", "nums", "0"}).integer_value, 4);
  EXPECT_EQ(Exec(db, {"LRANGE", "nums", "0", "-1"}).ToDisplayString(),
            "0 1 2 3");
  EXPECT_EQ(Exec(db, {"LINDEX", "nums", "-1"}).ToDisplayString(), "3");
}

TEST(Lists, LsetAndLinsert) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"RPUSH", "nums", "1", "2", "3"}).integer_value, 3);
  EXPECT_EQ(Exec(db, {"LSET", "nums", "1", "10"}).ToDisplayString(), "OK");
  EXPECT_EQ(Exec(db, {"LINSERT", "nums", "AFTER", "10", "11"}).integer_value,
            4);
  EXPECT_EQ(Exec(db, {"LRANGE", "nums", "0", "-1"}).ToDisplayString(),
            "1 10 11 3");
}

TEST(Lists, PopAndLength) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"RPUSH", "nums", "1", "2", "3"}).integer_value, 3);
  EXPECT_EQ(Exec(db, {"LPOP", "nums", "2"}).ToDisplayString(), "1 2");
  EXPECT_EQ(Exec(db, {"RPOP", "nums"}).ToDisplayString(), "3");
  EXPECT_EQ(Exec(db, {"LLEN", "nums"}).integer_value, 0);
}
