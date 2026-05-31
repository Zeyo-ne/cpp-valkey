#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "test_utils.h"

TEST(Geo, BasicGeoOperations) {
  valkey::Database db;

  EXPECT_EQ(Exec(db, {"GEOADD", "cities", "37.6173", "55.7558", "moscow",
                      "30.3141", "59.9386", "spb"})
                .integer_value,
            2);
  EXPECT_EQ(Exec(db, {"GEOPOS", "cities", "moscow", "none"}).ToDisplayString(),
            "37.6173,55.7558 (nil)");

  const auto geodist = Exec(db, {"GEODIST", "cities", "moscow", "spb", "km"});
  const auto dist = valkey::ParseDouble(geodist.string_value);
  ASSERT_TRUE(dist.has_value());
  EXPECT_GT(*dist, 600.0);
  EXPECT_LT(*dist, 650.0);
}

TEST(Geo, GeosearchOrderAndStore) {
  valkey::Database db;

  Exec(db, {"GEOADD", "g", "37.6173", "55.7558", "center", "37.7000", "55.7500",
            "near", "30.3141", "59.9386", "far"});

  EXPECT_EQ(Exec(db, {"GEOSEARCH", "g", "FROMLONLAT", "37.6173", "55.7558",
                      "BYRADIUS", "1000", "km", "ASC", "COUNT", "2"})
                .ToDisplayString(),
            "center near");
  EXPECT_EQ(Exec(db, {"GEOSEARCH", "g", "FROMLONLAT", "37.6173", "55.7558",
                      "BYRADIUS", "1000", "km", "DESC", "COUNT", "2"})
                .ToDisplayString(),
            "far near");

  EXPECT_EQ(Exec(db, {"GEOSEARCHSTORE", "near", "g", "FROMLONLAT", "37.6173",
                      "55.7558", "BYRADIUS", "700", "km"})
                .integer_value,
            3);
  EXPECT_EQ(Exec(db, {"TYPE", "near"}).ToDisplayString(), "zset");
}

TEST(Geo, ValidationAndTtlAndWrapAround) {
  valkey::Database db;

  EXPECT_TRUE(Exec(db, {"GEOADD", "bad", "181", "0", "p"}).IsError());
  EXPECT_TRUE(Exec(db, {"GEOADD", "bad", "0", "91", "p"}).IsError());
  EXPECT_TRUE(Exec(db, {"GEOSEARCH", "bad", "FROMLONLAT", "-181", "0",
                        "BYRADIUS", "10", "km"})
                  .IsError());

  Exec(db, {"GEOADD", "wrap", "179.9000", "0.0000", "east", "-179.9000",
            "0.0000", "west"});
  EXPECT_EQ(Exec(db, {"GEOSEARCH", "wrap", "FROMLONLAT", "179.9500", "0.0000",
                      "BYRADIUS", "30", "km", "ASC"})
                .ToDisplayString(),
            "east west");

  Exec(db, {"EXPIRE", "wrap", "1"});
  std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  EXPECT_EQ(Exec(db, {"GEOSEARCH", "wrap", "FROMLONLAT", "179.9500", "0.0000",
                      "BYRADIUS", "30", "km", "ASC"})
                .ToDisplayString(),
            "(empty)");
}

TEST(Geo, GeosearchNearPoleKeepsValidCandidates) {
  valkey::Database db;

  Exec(db,
       {"GEOADD", "polar", "0.0", "89.9", "origin", "90.0", "89.9", "near"});

  EXPECT_EQ(Exec(db, {"GEOSEARCH", "polar", "FROMLONLAT", "0.0", "89.9",
                      "BYRADIUS", "30", "km", "ASC"})
                .ToDisplayString(),
            "origin near");
}
