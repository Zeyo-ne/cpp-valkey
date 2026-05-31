#ifndef VALKEY_TEST_UTILS_H
#define VALKEY_TEST_UTILS_H

#include <initializer_list>
#include <string>
#include <vector>

#include "valkey/database.h"

inline valkey::Reply Exec(valkey::Database& db,
                          std::initializer_list<std::string> tokens) {
  return db.Execute(std::vector<std::string>(tokens));
}

#endif
