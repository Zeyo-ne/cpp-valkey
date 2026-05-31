#include <gtest/gtest.h>

#include "test_utils.h"

TEST(Common, KeysExistsDelAndDbsize) {
  valkey::Database db;

  Exec(db, {"SET", "alpha", "1"});
  Exec(db, {"SET", "beta", "2"});

  EXPECT_EQ(Exec(db, {"KEYS", "*a*"}).ToDisplayString(), "alpha beta");
  EXPECT_EQ(Exec(db, {"EXISTS", "alpha", "beta", "gamma"}).integer_value, 2);
  EXPECT_EQ(Exec(db, {"DBSIZE"}).integer_value, 2);

  EXPECT_EQ(Exec(db, {"DEL", "alpha", "beta"}).integer_value, 2);
  EXPECT_EQ(Exec(db, {"DBSIZE"}).integer_value, 0);
}

TEST(Common, MemoryUsageAndMissing) {
  valkey::Database db;

  Exec(db, {"SET", "alpha", "1"});
  const auto mem = Exec(db, {"MEMORY", "USAGE", "alpha"});
  EXPECT_GT(mem.integer_value, 0);
  EXPECT_EQ(Exec(db, {"MEMORY", "USAGE", "missing"}).ToDisplayString(),
            "(nil)");
}

TEST(Common, ConfigMaxMemoryAndOom) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"CONFIG", "SET", "maxmemory", "1"}).ToDisplayString(),
            "OK");
  EXPECT_TRUE(Exec(db, {"SET", "k", "value"}).IsError());
  EXPECT_EQ(Exec(db, {"CONFIG", "GET", "maxmemory"}).integer_value, 1);
}
