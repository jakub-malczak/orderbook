cmake_minimum_required(VERSION 3.20)
project(orderbook LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(ORDERBOOK_SANITIZE "Enable address and undefined behaviour sanitizers" OFF)
option(ORDERBOOK_BUILD_BENCHMARKS "Build the benchmarks" OFF)

include(CheckIPOSupported)
check_ipo_supported(RESULT ORDERBOOK_LTO_SUPPORTED OUTPUT ORDERBOOK_LTO_OUTPUT)
if(ORDERBOOK_LTO_SUPPORTED)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

add_library(orderbook src/itch.cpp src/order_book.cpp)
target_include_directories(orderbook PUBLIC include)
target_compile_options(orderbook PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

if(ORDERBOOK_SANITIZE)
  target_compile_options(orderbook PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(orderbook PUBLIC -fsanitize=address,undefined)
endif()

add_library(orderbook_replay replay/itch_replay.cpp)
target_include_directories(orderbook_replay PUBLIC replay)
target_link_libraries(orderbook_replay PUBLIC orderbook)
target_compile_options(orderbook_replay PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

add_executable(itch_replay replay/main.cpp)
target_link_libraries(itch_replay PRIVATE orderbook_replay)
target_compile_options(itch_replay PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

include(CTest)
if(BUILD_TESTING)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
    GIT_SHALLOW TRUE
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  add_executable(orderbook_tests
    tests/big_endian_test.cpp
    tests/itch_replay_test.cpp
    tests/itch_test.cpp
    tests/level_test.cpp
    tests/order_book_test.cpp
    tests/order_index_map_test.cpp
    tests/order_pool_test.cpp
    tests/price_levels_test.cpp
    tests/random_test.cpp
  )
  target_link_libraries(orderbook_tests PRIVATE orderbook orderbook_replay GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(orderbook_tests)
endif()

if(ORDERBOOK_BUILD_BENCHMARKS)
  if(ORDERBOOK_SANITIZE)
    message(FATAL_ERROR "Benchmarks are meaningless with sanitizers enabled")
  endif()

  include(FetchContent)
  FetchContent_Declare(
    benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.10.0
    GIT_SHALLOW TRUE
  )
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(benchmark)

  add_library(orderbook_bench_commands bench/commands.cpp)
  target_link_libraries(orderbook_bench_commands PUBLIC orderbook)

  add_executable(orderbook_benchmark bench/order_book_benchmark.cpp)
  target_link_libraries(orderbook_benchmark PRIVATE orderbook_bench_commands benchmark::benchmark_main)

  add_executable(orderbook_latency bench/latency.cpp)
  target_link_libraries(orderbook_latency PRIVATE orderbook_bench_commands)
endif()
