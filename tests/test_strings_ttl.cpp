#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "test_utils.h"

TEST(Strings, SetGetAppendAndStrlen) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"SET", "name", "alex"}).ToDisplayString(), "OK");
  EXPECT_EQ(Exec(db, {"GET", "name"}).ToDisplayString(), "alex");
  EXPECT_EQ(Exec(db, {"APPEND", "name", "ey"}).integer_value, 6);
  EXPECT_EQ(Exec(db, {"STRLEN", "name"}).integer_value, 6);
}

TEST(Strings, ExpireAndTtlLifecycle) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"SET", "temp", "x"}).ToDisplayString(), "OK");
  EXPECT_EQ(Exec(db, {"EXPIRE", "temp", "1"}).integer_value, 1);

  const auto ttl_now = Exec(db, {"TTL", "temp"});
  EXPECT_GE(ttl_now.integer_value, 0);
  EXPECT_LE(ttl_now.integer_value, 1);

  std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  EXPECT_EQ(Exec(db, {"GET", "temp"}).ToDisplayString(), "(nil)");
  EXPECT_EQ(Exec(db, {"TTL", "temp"}).integer_value, -2);
}

TEST(Strings, WrongTypeOnStringCommands) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"RPUSH", "nums", "1"}).integer_value, 1);
  EXPECT_TRUE(Exec(db, {"GET", "nums"}).IsError());
  EXPECT_TRUE(Exec(db, {"APPEND", "nums", "2"}).IsError());
}
