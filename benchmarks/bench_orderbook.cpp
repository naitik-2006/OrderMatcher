#include <benchmark/benchmark.h>
#include "orderBook.hpp"
#include "BenchmarkHelpers.hpp"
#include <algorithm>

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
        
        #ifndef NDEBUG
        OrderBook::totalOrdersAdded = 0;
        OrderBook::currentOrderCount = 0;
        #endif
        
        state.ResumeTiming();

        for (const auto& o : kOrders){
            book.addOrder(o);;
        }

        #ifndef NDEBUG
        assert(OrderBook::currentOrderCount <= kOrders.size());
        assert(OrderBook::totalOrdersAdded == kOrders.size());
        #endif

        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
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
    std::vector<Order> shuffledOrders = kOrders;
    std::shuffle(shuffledOrders.begin(), shuffledOrders.end(), getRng());

    for (auto _ : state) {
        // PauseTiming: fill the book, don't measure this
        state.PauseTiming();
        OrderBook book;
        
        #ifndef NDEBUG
        OrderBook::totalOrdersAdded = 0;
        OrderBook::currentOrderCount = 0;
        #endif
        
        for (const auto& o : kOrders)
            book.addOrder(o);
        
        #ifndef NDEBUG
        assert(OrderBook::currentOrderCount <= kOrders.size());
        assert(OrderBook::totalOrdersAdded == kOrders.size());
        #endif
        
        state.ResumeTiming();

        // Only measure the cancellation
        for (const auto& o : shuffledOrders)
            benchmark::DoNotOptimize(book.deleteOrder(o.id));
        
        assert(book.getBidBook().empty());
        assert(book.getAskBook().empty());
        
        #ifndef NDEBUG
        assert(OrderBook::currentOrderCount == 0);
        assert(OrderBook::totalOrdersAdded == kOrders.size());
        #endif
        
        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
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
    std::vector<Order> shuffledOrders = kOrders;
    std::shuffle(shuffledOrders.begin(), shuffledOrders.end(), getRng());

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        
        #ifndef NDEBUG
        OrderBook::totalOrdersAdded = 0;
        OrderBook::currentOrderCount = 0;
        #endif
        
        for (const auto& o : kOrders)
            book.addOrder(o);
        
            #ifndef NDEBUG
            assert(OrderBook::totalOrdersAdded == kOrders.size());
            assert(OrderBook::currentOrderCount <= kOrders.size());
            #endif

        state.ResumeTiming();
        
        for (const auto& o : shuffledOrders) {
            uint32_t newPrice = o.price + 500;
            uint32_t newQty   = o.quantity + 10;
            benchmark::DoNotOptimize(book.modifyOrder(o.id, newPrice, newQty));
        }

        #ifndef NDEBUG
        assert(OrderBook::totalOrdersAdded == kOrders.size());
        assert(OrderBook::currentOrderCount <= kOrders.size());
        #endif

        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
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

    std::vector<Order> cancelBatch = kSmallBatch;
    std::shuffle(cancelBatch.begin(), cancelBatch.end(), getRng());

    std::vector<Order> modifyBatch = kSmallBatch;
    std::shuffle(modifyBatch.begin(), modifyBatch.end(), getRng());

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        
        #ifndef NDEBUG
        OrderBook::totalOrdersAdded = 0;
        OrderBook::currentOrderCount = 0;
        #endif
        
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
            benchmark::DoNotOptimize(book.deleteOrder(cancelBatch[i].id));

        // 10% modifies
        for (int i = 0; i < n_modify; i++) {
            uint32_t newPrice = modifyBatch[i].price + 50;
            uint32_t newQty   = modifyBatch[i].quantity + 100;
            benchmark::DoNotOptimize(book.modifyOrder(modifyBatch[i].id, newPrice, newQty));
        }
        
        #ifndef NDEBUG
        assert(OrderBook::totalOrdersAdded == kSmallBatch.size() + n_add);
        assert(OrderBook::currentOrderCount <= kSmallBatch.size() + n_add - n_cancel);
        #endif

        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * total);
}
BENCHMARK(BM_MixedWorkload)
    ->Unit(benchmark::kMicrosecond)
    ->Iterations(50);

BENCHMARK_MAIN();