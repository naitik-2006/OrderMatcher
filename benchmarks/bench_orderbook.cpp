#include <benchmark/benchmark.h>
#include "orderBook.hpp"
#include "BenchmarkHelpers.hpp"
#include <algorithm>

// ─────────────────────────────────────────────
// Pre-generated datasets (generated once, reused across all benchmarks)
// ─────────────────────────────────────────────
static const std::vector<Order> kOrders     = generateOrders(100000, 1000);
static const std::vector<Order> kSmallBatch = generateOrders(100000, 1000);

// Statistics Helpers
auto p99_stat = [](const std::vector<double>& v) -> double {
    if (v.empty()) return 0;
    std::vector<double> copy = v;
    std::sort(copy.begin(), copy.end());
    return copy[static_cast<size_t>(0.99 * static_cast<double>(copy.size() - 1))];
};

auto median_stat = [](const std::vector<double>& v) -> double {
    if (v.empty()) return 0;
    std::vector<double> copy = v;
    std::sort(copy.begin(), copy.end());
    return copy[copy.size() / 2];
};

auto peak_stat = [](const std::vector<double>& v) -> double {
    if (v.empty()) return 0;
    return *std::max_element(v.begin(), v.end());
};

// ─────────────────────────────────────────────
// 1. addOrder
// ─────────────────────────────────────────────
static void BM_AddOrder(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        
        #ifndef NDEBUG
        OrderBook::totalOrdersAdded = 0;
        OrderBook::currentOrderCount = 0;
        #endif
        
        state.ResumeTiming();
        
        for (const auto& o : kOrders){
            book.addOrder(o);
        }
        
        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
        
        // Expose the number of active nodes in the memory pool
        // This confirms we are using the pool and not allocating on the heap
        state.counters["PoolActive"] = benchmark::Counter(book.active(), benchmark::Counter::kDefaults);
        
        // Example of state counter: tracking total orders added during this specific iteration
        #ifndef NDEBUG
        state.counters["TotalAdded"] = benchmark::Counter(OrderBook::totalOrdersAdded, benchmark::Counter::kDefaults);
        #endif
    }

    // Set the number of items processed to calculate throughput (items/s)
    state.SetItemsProcessed(state.iterations() * kOrders.size());
    
    // Custom counter for average latency per order (ns/order)
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * kOrders.size()),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}

BENCHMARK(BM_AddOrder)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->ComputeStatistics("p99", p99_stat)
    ->ComputeStatistics("median", median_stat)
    ->ComputeStatistics("peak", peak_stat)
    ->DisplayAggregatesOnly(true);

// ─────────────────────────────────────────────
// 2. cancelOrder
// ─────────────────────────────────────────────
static void BM_CancelOrder(benchmark::State& state) {
    std::vector<Order> shuffledOrders = kOrders;
    std::shuffle(shuffledOrders.begin(), shuffledOrders.end(), getRng());

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        for (const auto& o : kOrders) book.addOrder(o);
        state.ResumeTiming();

        for (const auto& o : kOrders)
            benchmark::DoNotOptimize(book.deleteOrder(o.id));
        
        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * kOrders.size());
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * kOrders.size()),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}

BENCHMARK(BM_CancelOrder)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->ComputeStatistics("p99", p99_stat)
    ->ComputeStatistics("median", median_stat)
    ->ComputeStatistics("peak", peak_stat)
    ->DisplayAggregatesOnly(true);

// ─────────────────────────────────────────────
// 3. modifyOrder
// ─────────────────────────────────────────────
static void BM_ModifyOrder(benchmark::State& state) {
    std::vector<Order> shuffledOrders = kOrders;
    std::shuffle(shuffledOrders.begin(), shuffledOrders.end(), getRng());

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        for (const auto& o : kOrders) book.addOrder(o);
        state.ResumeTiming();
        
        for (const auto& o : shuffledOrders) {
            uint32_t newPrice = o.price + 500;
            uint32_t newQty   = o.quantity + 10;
            benchmark::DoNotOptimize(book.modifyOrder(o.id, newPrice, newQty));
        }

        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * kOrders.size());
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * kOrders.size()),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}

BENCHMARK(BM_ModifyOrder)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->ComputeStatistics("p99", p99_stat)
    ->ComputeStatistics("median", median_stat)
    ->ComputeStatistics("peak", peak_stat)
    ->DisplayAggregatesOnly(true);

// ─────────────────────────────────────────────
// 4. Mixed realistic workload (70% add, 20% cancel, 10% modify)
// ─────────────────────────────────────────────
static void BM_MixedWorkload(benchmark::State& state) {
    const int n_add    = 70000;
    const int n_cancel = 20000;
    const int n_modify = 10000;
    const int total    = n_add + n_cancel + n_modify;

    std::vector<Order> cancelBatch = kOrders;
    std::shuffle(cancelBatch.begin(), cancelBatch.end(), getRng());

    std::vector<Order> modifyBatch = kOrders;
    std::shuffle(modifyBatch.begin(), modifyBatch.end(), getRng());

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        for (int i = 0; i < 50000; i++) book.addOrder(kOrders[i]);
        state.ResumeTiming();

        for (int i = 0; i < n_add; i++) book.addOrder(kOrders[i]);
        for (int i = 0; i < n_cancel; i++) benchmark::DoNotOptimize(book.deleteOrder(cancelBatch[i].id));
        for (int i = 0; i < n_modify; i++) {
            benchmark::DoNotOptimize(book.modifyOrder(modifyBatch[i].id, modifyBatch[i].price + 5, modifyBatch[i].quantity));
        }
        
        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * total);
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * total),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}

BENCHMARK(BM_MixedWorkload)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->ComputeStatistics("p99", p99_stat)
    ->ComputeStatistics("median", median_stat)
    ->ComputeStatistics("peak", peak_stat)
    ->DisplayAggregatesOnly(true);

BENCHMARK_MAIN();