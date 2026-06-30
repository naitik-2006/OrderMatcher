/*
 * Modes:
 *   1. Interactive  — add/delete/modify orders manually
 *   2. Demo         — preset order sequence with trade printout
 *   3. Concurrency  — demonstrate SPSC queue: one producer thread, engine thread
 *   4. Latency      — standalone nanosecond latency benchmark (no Google Benchmark needed)
 *   5. Gateway      — start OrderGateway (TCP) + MarketGateway (UDP) + engine (use netcat to send orders)
*/

#include "orderBook.hpp"
#include "trade.hpp"
#include "spsc_queue.hpp"

#include <iostream>
#include <iomanip>
#include <string>
#include <limits>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <numeric>
#include <random>
#include <csignal>

struct ConsolePrinter : public TradeListener {
    void onTrade(const Trade& t) noexcept override {
        std::cout << "\033[32m"  // green
                  << "  [FILL] trade_id=" << t.trade_id
                  << "  taker=" << t.taker_id
                  << "  maker=" << t.maker_id
                  << "  price=" << t.price
                  << "  qty="   << t.quantity
                  << "\033[0m\n";
    }
};

static void printSeparator() {
    std::cout << "\n\033[90m" << std::string(60, '-') << "\033[0m\n";
}

static void printBanner(const std::string& title) {
    printSeparator();
    std::cout << "  \033[1;36m" << title << "\033[0m\n";
    printSeparator();
}
template<typename T>
static T readU(const std::string& prompt) {
    T value;
    std::cout << prompt;
    while (!(std::cin >> value)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid input. " << prompt;
    }
    return value;
}

static OrderSide readSide() {
    int choice;
    std::cout << "  Side (0=BUY, 1=SELL): ";
    while (!(std::cin >> choice) || (choice != 0 && choice != 1)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "  Invalid. Side (0=BUY, 1=SELL): ";
    }
    return static_cast<OrderSide>(choice);
}

static const char* sideStr(OrderSide s) {
    return s == OrderSide::BUY ? "\033[32mBUY \033[0m" : "\033[31mSELL\033[0m";
}

static void handleAddOrder(OrderBook& book) {
    printBanner("Add Order");
    uint64_t id  = readU<uint64_t>("  Order ID  : ");
    uint32_t px  = readU<uint32_t>("  Price     : ");
    uint32_t qty = readU<uint32_t>("  Quantity  : ");
    OrderSide s  = readSide();
    book.addOrder(Order(id, px, qty, s, OrderType::LIMIT));
    std::cout << "  >> Order " << id << " queued.\n";
}

static void handleDeleteOrder(OrderBook& book) {
    printBanner("Cancel Order");
    uint64_t id = readU<uint64_t>("  Order ID: ");
    auto r = book.deleteOrder(id);
    if (r) std::cout << "  >> Order " << *r << " cancelled.\n";
    else   std::cout << "  >> Order " << id << " not found.\n";
}

static void handleModifyOrder(OrderBook& book) {
    printBanner("Modify Order");
    uint64_t id  = readU<uint64_t>("  Order ID    : ");
    uint32_t px  = readU<uint32_t>("  New Price   : ");
    uint32_t qty = readU<uint32_t>("  New Quantity: ");
    auto r = book.modifyOrder(id, px, qty);
    if (r) std::cout << "  >> Order " << *r << " modified.\n";
    else   std::cout << "  >> Order " << id << " not found.\n";
}

// MODE 2: Demo — preset scenario with live fill printout
static void runDemo() {
    printBanner("Demo: Preset Order Sequence");

    ConsolePrinter printer;
    OrderBook book(&printer);

    std::cout << "\n\033[1m[Phase 1] Populating the order book (no matches yet)\033[0m\n\n";

    struct OrderSpec { uint64_t id; uint32_t price; uint32_t qty; OrderSide side; };
    OrderSpec phase1[] = {
        {1, 9900, 10, OrderSide::BUY},
        {2, 9850, 15, OrderSide::BUY},
        {3, 9800, 20, OrderSide::BUY},
        {4, 10100, 12, OrderSide::SELL},
        {5, 10200,  8, OrderSide::SELL},
        {6, 10500, 25, OrderSide::SELL},
    };
    for (auto& s : phase1) {
        std::cout << "  Add " << sideStr(s.side)
                  << "  qty=" << std::setw(4) << s.qty
                  << "  @ "   << s.price
                  << "  id="  << s.id << "\n";
        book.addOrder(Order(s.id, s.price, s.qty, s.side, OrderType::LIMIT));
    }
    std::cout << "\nOrder Book:\n";
    book.printBook();

    // ── Phase 2: Aggressive buy crosses the spread ───────────────────────────
    printSeparator();
    std::cout << "\033[1m[Phase 2] Aggressive BUY crosses the spread → FILL\033[0m\n\n";
    std::cout << "  Add BUY  qty=5  @ 10100 (crosses best ask 10100)\n";
    book.addOrder(Order(7, 10100, 5, OrderSide::BUY, OrderType::LIMIT));
    std::cout << "\nOrder Book after match:\n";
    book.printBook();

    // ── Phase 3: Large buy sweeps multiple ask levels ────────────────────────
    printSeparator();
    std::cout << "\033[1m[Phase 3] Large BUY sweeps multiple ask levels → multiple FILLs\033[0m\n\n";
    std::cout << "  Add BUY  qty=20  @ 10500 (sweeps 10100 and 10200 levels)\n";
    book.addOrder(Order(8, 10500, 20, OrderSide::BUY, OrderType::LIMIT));
    std::cout << "\nOrder Book after sweep:\n";
    book.printBook();

    // ── Phase 4: Cancel ──────────────────────────────────────────────────────
    printSeparator();
    std::cout << "\033[1m[Phase 4] Cancel order 3 (BUY 20 @ 9800)\033[0m\n\n";
    book.deleteOrder(3);
    std::cout << "\nFinal Order Book:\n";
    book.printBook();

    printSeparator();
    std::cout << "\033[1;32m  Demo complete!\033[0m\n";
}

// MODE 3: Concurrency — producer thread + engine thread via SPSC queue
static void runConcurrencyDemo() {
    printBanner("SPSC Queue Concurrency Demo");

    constexpr int N = 200;
    auto queue = std::make_unique<OrderQueue>();
    std::atomic<bool> done{false};

    // Count fills
    struct FillCounter : public TradeListener {
        std::atomic<uint64_t> count{0};
        void onTrade(const Trade& t) noexcept override {
            count.fetch_add(1, std::memory_order_relaxed);
        }
    } counter;

    OrderBook book(&counter);

    // Producer thread: pushes N buy + N sell orders
    std::thread producer([&]() {
        std::cout << "\n  [Producer] Sending " << N*2 << " orders via SPSC queue...\n";
        for (int i = 0; i < N; i++) {
            Order buy (i*2+1, 10000, 10, OrderSide::BUY,  OrderType::LIMIT);
            Order sell(i*2+2, 10000, 10, OrderSide::SELL, OrderType::LIMIT);
            
            EngineCmd buy_cmd{EngineCmdType::ADD, buy};
            EngineCmd sell_cmd{EngineCmdType::ADD, sell};
            
            while (!queue->push(buy_cmd))  {}
            while (!queue->push(sell_cmd)) {}
        }
        done.store(true, std::memory_order_release);
        std::cout << "  [Producer] Done. All " << N*2 << " orders sent.\n";
    });

    // Engine (this thread): pops and matches
    std::cout << "  [Engine]   Matching...\n";
    EngineCmd cmd;
    while (!done.load(std::memory_order_acquire) || !queue->empty()) {
        if (queue->pop(cmd)) {
            if (cmd.type == EngineCmdType::ADD) {
                book.addOrder(cmd.order);
            }
        }
    }

    producer.join();

    std::cout << "\n  \033[1;32mResult:\033[0m\n";
    std::cout << "    Orders sent  : " << N*2 << "\n";
    std::cout << "    Fills fired  : " << counter.count.load() << "  (expected " << N << ")\n";
    printSeparator();
}

// MODE 4: Standalone Latency Benchmark (no external dependency)
static void runLatencyBenchmark() {
    printBanner("Standalone Latency Benchmark");

    constexpr int WARMUP = 10000;
    constexpr int N      = 100000;
    constexpr uint32_t MID = 10000;

    std::mt19937 rng(42);
    std::uniform_int_distribution<uint32_t> price_dist(MID - 500, MID + 500);
    std::uniform_int_distribution<uint32_t> qty_dist(1, 100);
    std::uniform_int_distribution<int> side_dist(0, 1);

    auto makeRandOrder = [&](uint64_t id) {
        OrderSide s = (side_dist(rng) == 0) ? OrderSide::BUY : OrderSide::SELL;
        return Order(id, price_dist(rng), qty_dist(rng), s, OrderType::LIMIT);
    };

    // Pre-generate orders
    std::vector<Order> orders;
    orders.reserve(WARMUP + N);
    for (int i = 0; i < WARMUP + N; i++)
        orders.push_back(makeRandOrder(i + 1));

    // Warm up
    std::cout << "\n  Warming up (" << WARMUP << " orders)...\n";
    {
        OrderBook warmup_book;
        for (int i = 0; i < WARMUP; i++) warmup_book.addOrder(orders[i]);
    }

    // Measure
    std::cout << "  Measuring (" << N << " orders)...\n\n";
    std::vector<int64_t> latencies;
    latencies.reserve(N);
    {
        OrderBook book;
        for (int i = WARMUP; i < WARMUP + N; i++) {
            auto t0 = std::chrono::steady_clock::now();
            book.addOrder(orders[i]);
            auto t1 = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()
            );
        }
    }

    // Stats
    std::sort(latencies.begin(), latencies.end());
    double mean = static_cast<double>(
        std::accumulate(latencies.begin(), latencies.end(), int64_t{0})
    ) / static_cast<double>(N);

    auto pct = [&](double p) {
        return latencies[static_cast<size_t>(p * 0.01 * static_cast<double>(N - 1))];
    };

    std::cout << std::fixed << std::setprecision(1);
    std::cout << "  +------------------------------+\n";
    std::cout << "  | addOrder() Latency (ns/call) |\n";
    std::cout << "  +------------------------------+\n";
    std::cout << "  | Mean   : " << std::setw(8) << mean          << " ns        |\n";
    std::cout << "  | Min    : " << std::setw(8) << latencies[0]   << " ns        |\n";
    std::cout << "  | P50    : " << std::setw(8) << pct(50)        << " ns        |\n";
    std::cout << "  | P90    : " << std::setw(8) << pct(90)        << " ns        |\n";
    std::cout << "  | P99    : " << std::setw(8) << pct(99)        << " ns        |\n";
    std::cout << "  | P99.9  : " << std::setw(8) << pct(99.9)      << " ns        |\n";
    std::cout << "  | Max    : " << std::setw(8) << latencies[N-1] << " ns        |\n";
    std::cout << "  +------------------------------+\n";
    std::cout << "\n  Throughput: "
              << std::setprecision(2)
              << (static_cast<double>(N) / mean * 1e9 / 1e6)
              << " M orders/sec\n";
    printSeparator();
}

// Main menu
static void printMenu() {
    std::cout << "\n\033[1;34m╔══════════════════════════════════════╗\033[0m\n";
    std::cout << "\033[1;34m║   Order Matching Engine — v3.0       ║\033[0m\n";
    std::cout << "\033[1;34m╠══════════════════════════════════════╣\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  1  Add Order                        \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  2  Cancel Order                     \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  3  Modify Order                     \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  4  Print Book                       \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  5  Run Demo (preset scenario)       \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  6  SPSC Concurrency Demo            \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  7  Standalone Latency Benchmark     \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m║\033[0m  0  Exit                             \033[1;34m║\033[0m\n";
    std::cout << "\033[1;34m╚══════════════════════════════════════╝\033[0m\n";
    std::cout << "  Choice: ";
}

int main() {
    ConsolePrinter printer;
    OrderBook book(&printer);

    int choice = -1;
    while (true) {
        printMenu();

        if (!(std::cin >> choice)) {
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            continue;
        }

        switch (choice) {
            case 1: handleAddOrder(book);    break;
            case 2: handleDeleteOrder(book); break;
            case 3: handleModifyOrder(book); break;
            case 4: printSeparator(); book.printBook(); break;
            case 5: runDemo();               break;
            case 6: runConcurrencyDemo();    break;
            case 7: runLatencyBenchmark();   break;
            case 0:
                std::cout << "\n  Goodbye!\n";
                return 0;
            default:
                std::cout << "  Unknown option.\n";
        }
    }
}