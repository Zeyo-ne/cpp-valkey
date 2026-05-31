#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "test_utils.h"

TEST(Sets, BasicMembershipAndCardinality) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"SADD", "s1", "a", "b", "c"}).integer_value, 3);
  EXPECT_EQ(Exec(db, {"SISMEMBER", "s1", "a"}).integer_value, 1);
  EXPECT_EQ(Exec(db, {"SISMEMBER", "s1", "z"}).integer_value, 0);
  EXPECT_EQ(Exec(db, {"SCARD", "s1"}).integer_value, 3);
}

TEST(Sets, AlgebraOperations) {
  valkey::Database db;

  Exec(db, {"SADD", "s1", "a", "b", "c"});
  Exec(db, {"SADD", "s2", "b", "c", "d"});

  EXPECT_EQ(Exec(db, {"SUNION", "s1", "s2"}).ToDisplayString(), "a b c d");
  EXPECT_EQ(Exec(db, {"SINTER", "s1", "s2"}).ToDisplayString(), "b c");
  EXPECT_EQ(Exec(db, {"SDIFF", "s1", "s2"}).ToDisplayString(), "a");
}

TEST(Sets, AlgebraAfterMutationAndTtl) {
  valkey::Database db;

  Exec(db, {"SADD", "x", "a", "b"});
  Exec(db, {"SADD", "y", "b", "c"});
  EXPECT_EQ(Exec(db, {"SUNION", "x", "y"}).ToDisplayString(), "a b c");

  EXPECT_EQ(Exec(db, {"SREM", "y", "c"}).integer_value, 1);
  EXPECT_EQ(Exec(db, {"SUNION", "x", "y"}).ToDisplayString(), "a b");

  Exec(db, {"SADD", "ttl_a", "p", "q"});
  Exec(db, {"SADD", "ttl_b", "q", "r"});
  Exec(db, {"EXPIRE", "ttl_b", "1"});

  std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  EXPECT_EQ(Exec(db, {"SUNION", "ttl_a", "ttl_b"}).ToDisplayString(), "p q");
}
