
#include <benchmark/benchmark.h>
#include <vector>
#include "orderBook.hpp"
#include "trade.hpp"
#include "BenchmarkHelpers.hpp"

// ─────────────────────────────────────────────────────────────────────────────
// A concrete TradeListener that does the minimum possible work:
// counts fills. Used to measure the real cost of the virtual dispatch.
// ─────────────────────────────────────────────────────────────────────────────
struct CountingListener : public TradeListener {
    uint64_t fill_count{0};
    void onTrade(const Trade& t) noexcept override {
        fill_count += t.quantity;   // do something non-trivial so compiler can't elide
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// A non-virtual struct with the same logic — for the static dispatch baseline.
// Demonstrates the template/CRTP upgrade path.
// ─────────────────────────────────────────────────────────────────────────────
struct StaticCountingListener {
    uint64_t fill_count{0};
    inline void onTrade(const Trade& t) noexcept {
        fill_count += t.quantity;
    }
};

// Orders that will cause many fills (tight spread = lots of matching)
static std::vector<Order> makeCrossingOrders(int n) {
    std::vector<Order> orders;
    orders.reserve(n * 2);
    uint64_t id = 1;
    for (int i = 0; i < n; ++i) {
        // Alternating buys and sells at the SAME price — every pair fully matches.
        orders.push_back(makeOrder(id++, OrderSide::BUY,  10000, 10));
        orders.push_back(makeOrder(id++, OrderSide::SELL, 10000, 10));
    }
    return orders;
}

static const std::vector<Order> kCrossing = makeCrossingOrders(50000);

// 1. Baseline: no listener registered (nullptr), maximum engine speed.
static void BM_Engine_NoListener(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;  // listener = nullptr by default
        state.ResumeTiming();

        for (const auto& o : kCrossing) {
            book.addOrder(o);
        }
        benchmark::DoNotOptimize(book);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * kCrossing.size());
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * kCrossing.size()),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}
BENCHMARK(BM_Engine_NoListener)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->DisplayAggregatesOnly(true);

// 2. Virtual dispatch: engine calls listener->onTrade() via vtable.
//    The listener is a CountingListener — same object every iteration,
static void BM_Engine_VirtualListener(benchmark::State& state) {
    CountingListener listener;

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book(&listener);
        listener.fill_count = 0;
        state.ResumeTiming();

        for (const auto& o : kCrossing) {
            book.addOrder(o);
        }
        benchmark::DoNotOptimize(book);
        benchmark::DoNotOptimize(listener.fill_count);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * kCrossing.size());
    state.counters["ns/order"] = benchmark::Counter(
        static_cast<double>(state.iterations() * kCrossing.size()),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
    state.counters["fills"] = listener.fill_count;
}
BENCHMARK(BM_Engine_VirtualListener)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(20)
    ->DisplayAggregatesOnly(true);

BENCHMARK_MAIN();
