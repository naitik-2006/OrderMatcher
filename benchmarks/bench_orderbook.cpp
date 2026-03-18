#include <benchmark/benchmark.h>
#include "orderBook.hpp"
#include "BenchmarkHelpers.hpp"

// ─────────────────────────────────────────────
// Pre-generated datasets (generated once, reused across all benchmarks)
// ─────────────────────────────────────────────
static const std::vector<Order> kOrders     = generateOrders(100000, 1000);
static const std::vector<Order> kSmallBatch = generateOrders(100000, 1000);

// ─────────────────────────────────────────────
// 1. addOrder
// ─────────────────────────────────────────────
static void BM_AddOrder(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        state.ResumeTiming();

        for (const auto& o : kOrders){
            book.addOrder(o);;
        }
    }

    state.SetItemsProcessed(state.iterations() * kOrders.size());
}
BENCHMARK(BM_AddOrder)
    ->Unit(benchmark::kMicrosecond)
    ->Iterations(50);

// ─────────────────────────────────────────────
// 2. cancelOrder
// ─────────────────────────────────────────────
static void BM_CancelOrder(benchmark::State& state) {
    for (auto _ : state) {
        // PauseTiming: fill the book, don't measure this
        state.PauseTiming();
        OrderBook book;
        for (const auto& o : kOrders)
            book.addOrder(o);
        state.ResumeTiming();

        // Only measure the cancellation
        for (const auto& o : kOrders)
            benchmark::DoNotOptimize(book.deleteOrder(o.id));
    }
    state.SetItemsProcessed(state.iterations() * kOrders.size());
}
BENCHMARK(BM_CancelOrder)
    ->Unit(benchmark::kMicrosecond)
    ->Iterations(50);

// ─────────────────────────────────────────────
// 3. modifyOrder
// ─────────────────────────────────────────────
static void BM_ModifyOrder(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        for (const auto& o : kOrders)
            book.addOrder(o);
        state.ResumeTiming();

        for (const auto& o : kOrders) {
            uint32_t newPrice = o.price + 5;
            uint32_t newQty   = o.quantity + 10;
            benchmark::DoNotOptimize(book.modifyOrder(o.id, newPrice, newQty));
        }
    }
    state.SetItemsProcessed(state.iterations() * kOrders.size());
}
BENCHMARK(BM_ModifyOrder)
    ->Unit(benchmark::kMicrosecond)
    ->Iterations(50);

// ─────────────────────────────────────────────
// 4. Mixed realistic workload (70% add, 20% cancel, 10% modify)
// ─────────────────────────────────────────────
static void BM_MixedWorkload(benchmark::State& state) {
    // Build mixed workload once
    // 700 adds, 200 cancels, 100 modifies out of every 1000 orders
    const int total    = static_cast<int>(kSmallBatch.size()); // 1000
    const int n_add    = 70000;
    const int n_cancel = 20000;
    const int n_modify = 10000;

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        // Pre-fill so cancel and modify have something to work on
        for (const auto& o : kSmallBatch)
            book.addOrder(o);
        state.ResumeTiming();

        // 70% adds
        for (int i = 0; i < n_add; i++){
            book.addOrder(kSmallBatch[i]);
        }
        benchmark::DoNotOptimize(book);

        // 20% cancels
        for (int i = 0; i < n_cancel; i++)
            benchmark::DoNotOptimize(book.deleteOrder(kSmallBatch[i].id));

        // 10% modifies
        for (int i = 0; i < n_modify; i++) {
            uint32_t newPrice = kSmallBatch[i].price + 5;
            uint32_t newQty   = kSmallBatch[i].quantity + 10;
            benchmark::DoNotOptimize(book.modifyOrder(kSmallBatch[i].id, newPrice, newQty));
        }
    }
    state.SetItemsProcessed(state.iterations() * total);
}
BENCHMARK(BM_MixedWorkload)
    ->Unit(benchmark::kMicrosecond)
    ->Iterations(50);

BENCHMARK_MAIN();