find_package(Threads REQUIRED)

# ── 1. OrderBook benchmarks (add / cancel / modify / mixed workload) ──────────
add_executable(run_benchmarks bench_orderbook.cpp)
target_link_libraries(run_benchmarks PRIVATE orderbook benchmark::benchmark Threads::Threads)

# ── 2. SPSC Queue benchmarks (throughput + round-trip latency) ────────────────
add_executable(bench_spsc bench_spsc.cpp)
target_include_directories(bench_spsc PRIVATE ${CMAKE_SOURCE_DIR}/orderbook/include)
target_link_libraries(bench_spsc PRIVATE orderbook benchmark::benchmark Threads::Threads)

# ── 3. TradeListener dispatch overhead (virtual vs. no listener) ──────────────
add_executable(bench_listener bench_trade_listener.cpp)
target_include_directories(bench_listener PRIVATE ${CMAKE_SOURCE_DIR}/orderbook/include)
target_link_libraries(bench_listener PRIVATE orderbook benchmark::benchmark Threads::Threads)