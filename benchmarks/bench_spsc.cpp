#include <benchmark/benchmark.h>
#include <thread>
#include <atomic>
#include <cstring>
#include "spsc_queue.hpp"
#include "order.hpp"
#include "BenchmarkHelpers.hpp"

// 1. Single-thread baseline: push N items then pop N items.
static void BM_SPSC_SingleThread(benchmark::State& state) {
    constexpr int N = 10000;
    auto queue = std::make_unique<OrderQueue>();
    
    const auto orders = generateOrders(N);

    for (auto _ : state) {
        // Push all
        for (const auto& o : orders) {
            EngineCmd cmd;
            cmd.type = EngineCmdType::ADD;
            cmd.order = o;
            while (!queue->push(cmd)) { /* spin if full */ }
        }
        // Pop all
        EngineCmd out;
        for (int i = 0; i < N; i++) {
            while (!queue->pop(out)) { /* spin if empty */ }
            benchmark::DoNotOptimize(out);
        }
    }
    state.SetItemsProcessed(state.iterations() * N * 2); // push + pop
    state.counters["ns/op"] = benchmark::Counter(
        static_cast<double>(state.iterations() * N),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}
BENCHMARK(BM_SPSC_SingleThread)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(10)
    ->DisplayAggregatesOnly(true);

// 2. Two-thread throughput: producer pushes as fast as possible,
//    consumer pops as fast as possible. Measures sustained throughput.
static void BM_SPSC_TwoThreadThroughput(benchmark::State& state) {
    constexpr int N = 100000;
    static OrderQueue queue;                   // shared between all benchmark runs
    static std::atomic<bool> go{false};
    static std::atomic<int>  popped{0};

    for (auto _ : state) {
        state.PauseTiming();
        go.store(false);
        popped.store(0);

        const auto orders = generateOrders(N);

        // Consumer thread
        std::thread consumer([&]() {
            while (!go.load(std::memory_order_acquire)) { /* wait for start */ }
            EngineCmd out_cmd;
            int count = 0;
            while (count < N) {
                if (queue.pop(out_cmd)) {
                    benchmark::DoNotOptimize(out_cmd);
                    count++;
                }
            }
            popped.store(count);
        });

        state.ResumeTiming();
        go.store(true, std::memory_order_release);

        // Producer: push N items
        for (const auto& o : orders) {
            EngineCmd cmd;
            cmd.type = EngineCmdType::ADD;
            cmd.order = o;
            while (!queue.push(cmd)) { /* spin back-pressure */ }
        }

        consumer.join();
        state.PauseTiming();

        // Verify
        state.counters["Popped"] = popped.load();
        state.ResumeTiming();
    }

    state.SetItemsProcessed(state.iterations() * N);
    state.counters["ns/item"] = benchmark::Counter(
        static_cast<double>(state.iterations() * N),
        benchmark::Counter::kIsRate | benchmark::Counter::kInvert
    );
}
BENCHMARK(BM_SPSC_TwoThreadThroughput)
    ->Unit(benchmark::kNanosecond)
    ->Repetitions(5)
    ->DisplayAggregatesOnly(true)
    ->MeasureProcessCPUTime();

BENCHMARK_MAIN();
