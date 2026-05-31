cmake_minimum_required(VERSION 3.16)

project(
    labwork10
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(GTest QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )
    FetchContent_MakeAvailable(googletest)
endif()

add_library(valkey_core
    src/database_helpers.cpp
    src/database_reply.cpp
    src/database_core.cpp
    src/database_strings.cpp
    src/database_lists.cpp
    src/database_sets.cpp
    src/database_geo.cpp
    src/database_system.cpp
    src/database_parse.cpp
)
target_include_directories(valkey_core PUBLIC include)

add_executable(valkey src/main.cpp)
target_link_libraries(valkey PRIVATE valkey_core)

add_executable(valkey_tests
    tests/test_parsers.cpp
    tests/test_strings_ttl.cpp
    tests/test_lists.cpp
    tests/test_sets.cpp
    tests/test_geo.cpp
    tests/test_common.cpp
    tests/test_dispatch.cpp
)
target_link_libraries(valkey_tests PRIVATE valkey_core GTest::gtest_main)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME valkey_tests COMMAND valkey_tests)
endif()
