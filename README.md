# OrderMatcher

A high-performance C++ Order Matching Engine designed for low-latency trading simulations. This V1 implementation focuses on strict Price-Time priority matching using standard STL containers with an eye toward future custom memory optimizations.

## Performance Benchmarks

The following benchmarks were conducted on a 12-core CPU @ 2611 MHz. Results show the throughput in items per second.

| Benchmark | Debug Mode (with tracking) | Release Mode (Optimized) |
| :--- | :--- | :--- |
| **Add Order** | 645.16 k/s | **4.64 M/s** |
| **Cancel Order** | 2.04 M/s | **14.55 M/s** |
| **Modify Order** | 1.01 M/s | **8.00 M/s** |
| **Mixed Workload** | 767.39 k/s | **6.04 M/s** |

> [!NOTE]
> Debug mode includes additional integrity tracking and assertions which are disabled in the Release build for maximum performance.

### High-Performance Architecture (V2)

The V2 implementation introduced an intrusive linked list and a custom `MemoryPool` that completely eliminates standard heap allocations (`new`/`delete`) from the critical path. The memory pool provides cache-friendly `O(1)` allocation for every order.

**Why hasn't performance breached 50M+ items/sec?**
The `MemoryPool` resolved the allocation bottleneck, pulling latency down nicely. However, the order matching pipeline is now bottlenecked by associative container lookups:
1. `std::map<Price, PriceLevel>` (Red-Black Tree) for price tiers requires `O(log N)` tree traversal, causing cache misses.
2. `std::unordered_map<OrderId, OrderIdx>` for `O(1)` order lookup has a noticeable constant-factor overhead for hashing.

These standard container operations account for the remaining base cost of ~60-80ns per order. The next step to achieve ultra-low latency is substituting the `std::map` array with a custom `flat_map` or an indexed array.


| Benchmark | Debug Mode (with tracking) | Release Mode (Optimized) | Per-Order Latency |
| :--- | :--- | :--- | :--- |
| **Add Order** | 645.16 k/s | **9.29 M/s** | ~107-138 ns/order |
| **Cancel Order** | 2.04 M/s | **26.9 M/s** | ~35-50 ns/order |
| **Modify Order** | 1.01 M/s | **14.6 M/s** | ~65-90 ns/order |
| **Mixed Workload** | 767.39 k/s | **13.0 M/s** | ~70-95 ns/order |

## Build Instructions

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release
./benchmarks/Release/run_benchmarks.exe
```

## Folder Structure

```text
OrderMatcher/
├── benchmarks/         # Performance testing suite & helpers
│   ├── BenchmarkHelpers.hpp
│   └── bench_orderbook.cpp
├── data/               # Project data & sample orders
├── design_decisions.md # Tactical design documentation
├── engine/             # Engine orchestration logic
├── orderbook/          # Core matching implementation
│   ├── include/        # Headers (orderbook.hpp, order.hpp)
│   └── src/            # Implementation (orderbook.cpp)
├── src/                # Project entry point (main.cpp)
├── tests/              # Unit testing suite (tests.cpp)
├── CMakeLists.txt      # Build configuration
├── README.md           # Project overview & benchmarks
└── v1.md               # Architecture & milestones
```