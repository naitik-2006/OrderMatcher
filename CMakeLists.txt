cmake_minimum_required(VERSION 3.14)
project(OrderMatcher)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable Link Time Optimization (LTO) globally
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
# 1. Fetch Google Benchmark directly from GitHub
include(FetchContent)
FetchContent_Declare(
  googlebenchmark
  GIT_REPOSITORY https://github.com/google/benchmark.git
  GIT_TAG v1.8.3
)
# Disable Google Benchmark's own internal tests to save compile time
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googlebenchmark)

# 2. Delegate to subdirectories
add_subdirectory(orderbook)
add_subdirectory(benchmarks)
add_subdirectory(tests)
add_subdirectory(gateway)
add_subdirectory(engine)


# 3. (Optional) Build main application (interactive CLI demo)
add_executable(order_matcher src/main.cpp)
target_link_libraries(order_matcher PRIVATE orderbook)

# 4. Full engine runner: gateway → SPSC queue → OrderBook
#    Needs a dedicated main — engine_runner.cpp is a library, not an entry point.
add_executable(engine_runner engine/src/engine_main.cpp)
target_include_directories(engine_runner PRIVATE
    engine/include
    orderbook/include
    gateway/include
)
target_link_libraries(engine_runner PRIVATE orderbook gateway engine)