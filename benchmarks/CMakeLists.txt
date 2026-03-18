find_package(Threads REQUIRED)

# Create the benchmark executable
add_executable(run_benchmarks bench_orderbook.cpp)

# Link your core math library AND Google Benchmark
target_link_libraries(run_benchmarks 
    PRIVATE 
    orderbook
    benchmark::benchmark 
    Threads::Threads
)