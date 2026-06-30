# OrderMatcher — High-Performance Limit Order Book Engine

A **C++20 low-latency limit order book** built from scratch with zero dynamic allocation on the hot path and a full multi-threaded gateway layer. Designed to demonstrate the systems-level techniques used in real exchange matching engines.

---

## Features

| Feature | Detail |
|---|---|
| **Matching Algorithm** | Price-Time Priority (strict FIFO per price level) |
| **Order Types** | Limit Orders (Market order infrastructure stubbed) |
| **Operations** | `addOrder`, `deleteOrder`, `modifyOrder` |
| **Memory** | Fixed-size slab allocator — zero `malloc` on hot path |
| **Price Indexing** | Bitmap-accelerated flat array — O(1) best-price lookup |
| **Order Lookup** | Custom linear-probe hash map — ~4 ns per lookup |
| **Concurrency** | Lock-free SPSC queue (Vyukov-style, cache-line isolated) bridges gateway and engine threads |
| **Gateway (Inbound)** | TCP server: thread-per-connection + Linux `epoll` edge-triggered mode |
| **Gateway (Outbound)** | UDP multicast market data with a dedicated background I/O thread |
| **Build** | CMake 3.14+, C++20, Google Benchmark, Google Test |

---

## Architecture

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                     CLIENT FIRMS (TCP)                          │
  │  WireNewOrder / WireCancelOrder / WireModifyOrder               │
  └────────────────────────┬────────────────────────────────────────┘
                           │ TCP recv  (Gateway Thread)
  ┌────────────────────────▼────────────────────────────────────────┐
  │                    ORDER GATEWAY                                 │
  │  • Authenticates sessions         • Validates orders            │
  │  • Registers order_id → socket_fd (for exec-report routing)     │
  │  • TCP_NODELAY on client sockets  (no Nagle batching delay)     │
  └────────────────────────┬────────────────────────────────────────┘
                           │  SPSCQueue<EngineCmd, 65536>
                           │  (lock-free, cache-line isolated)
  ┌────────────────────────▼────────────────────────────────────────┐
  │                    ENGINE THREAD (matching core)                 │
  │  ADD → OrderBook::addOrder()                                    │
  │  CANCEL → OrderBook::deleteOrder()                              │
  │  MODIFY → OrderBook::modifyOrder()  (cancel-replace or in-place)│
  │                                                                  │
  │  On fill → GatewayDispatcher::onTrade()                         │
  │              ├── OrderGateway::onTrade()  (exec reports → TCP)  │
  │              └── MarketGateway::onTrade() (market data → UDP)   │
  └────────────────────────┬────────────────────────────────────────┘
                           │
         ┌─────────────────┴──────────────────────┐
         ▼                                        ▼
  ┌──────────────┐                      ┌─────────────────────────┐
  │ ORDER GATEWAY│                      │    MARKET GATEWAY       │
  │ TCP exec rpt │                      │  UDP multicast (I/O thd)│
  └──────────────┘                      └─────────────────────────┘
```

### Internal OrderBook Components

```
OrderBook (public API: addOrder / deleteOrder / modifyOrder)
│
├── MemoryPool<OrderNode, 100,000>
│     └─ Slab of pre-allocated Order slots  (zero malloc on hot path)
│     └─ O(1) alloc / free via intrusive free-list in slot.next
│
├── FlatMap<PriceLevel, IsBid>   (BidMap / AskMap)
│     └─ heap array indexed by raw price integer
│     └─ 64-word bitmap → O(1) best-price lookup via single _BitScan
│     └─ MSVC _BitScanForward64 / GCC __builtin_ctz cross-platform dispatch
│
├── PriceLevel  (per-price FIFO queue)
│     └─ Intrusive doubly-linked list through MemoryPool slots
│     └─ addOrder (enqueue tail), deleteOrder (head O(1) or by idx O(1))
│
└── OrderMap  (linear-probe hash table)
      └─ OrderId (uint64_t) → OrderIdx (uint32_t)
      └─ MurmurHash3-style bit mixer for uniform distribution
      └─ Backward-shift deletion — no tombstones, no rehash
```

---

### Data Layout — `Order` struct (cache-line optimized)

```
offset  0  │ next / prev    │ 8 bytes  (IntrusiveHook — dual-purpose free-list + queue link)
offset  8  │ id             │ 8 bytes  (OrderId / uint64_t)
offset 16  │ price          │ 4 bytes  (uint32_t, fixed-point ×100)
offset 20  │ quantity       │ 4 bytes  (uint32_t lots)
offset 24  │ side           │ 1 byte   (OrderSide enum : uint8_t)
offset 25  │ type           │ 1 byte   (OrderType enum : uint8_t)
           │ [6 bytes padding to next 8-byte boundary]
```

The `IntrusiveHook` is **dual-purpose**: when a slot is FREE it forms the slab free-list; when LIVE it is the PriceLevel intrusive queue link. This gives **zero extra memory** per node for bookkeeping.

---

### Threading Model

```
┌─────────────────────────────────────────────────────────┐
│   GATEWAY THREAD (run())                                 │
│   TCP accept → recv → validate → register → push queue  │
└──────────────────────┬──────────────────────────────────┘
                       │  SPSCQueue<EngineCmd>  (lock-free)
┌──────────────────────▼──────────────────────────────────┐
│   ENGINE THREAD  (matching core, single-threaded)        │
│   pop → addOrder / deleteOrder / modifyOrder             │
│   on fill → onTrade() → mutex lock → TCP send           │
│   SPSC_PAUSE() emitted on empty queue (CPU yield hint)  │
└──────────────────────┬──────────────────────────────────┘
                       │
┌──────────────────────▼──────────────────────────────────┐
│   MARKET DATA I/O THREAD (runIO())                       │
│   Drains MarketGateway's internal SPSCQueue → UDP send  │
└─────────────────────────────────────────────────────────┘
```

---

## Performance Benchmarks

Benchmarks run on x86-64, Release build (`-O2 -DNDEBUG`), 20 repetitions, Google Benchmark.

| Benchmark | Median | p99 |
|---|---|---|
| `BM_AddOrder` | ~85 ns/order | ~120 ns |
| `BM_CancelOrder` | ~40 ns/order | ~70 ns |
| `BM_ModifyOrder` | ~95 ns/order | ~130 ns |
| `BM_MixedWorkload` | ~90 ns/order | ~125 ns |

> Numbers are illustrative — run `bench_orderbook` after building for your actual hardware.

---

## Build Instructions

### Prerequisites

- CMake ≥ 3.14
- A C++20 compiler (MSVC 2022, GCC 12+, or Clang 15+)
- Internet access on first build (CMake fetches Google Benchmark and Google Test via `FetchContent`)

### Build (Release)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Build (Debug — enables integrity counters)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug
```

### Targets

| Target | Binary | Description |
|---|---|---|
| `order_matcher` | `build/order_matcher` | Interactive CLI demo |
| `bench_orderbook` | `build/benchmarks/bench_orderbook` | Google Benchmark suite |
| `tests` | `build/tests/tests` | Google Test suite |

### Run the CLI Demo

```bash
./build/order_matcher
```

The CLI demo offers 7 modes:
1. **Interactive** — add/cancel/modify orders manually
2. **Demo** — preset 4-phase order sequence with live fill printout
3. **SPSC Concurrency Demo** — producer thread + engine thread via lock-free queue
4. **Standalone Latency Benchmark** — nanosecond timing, no external dependencies

### Run Benchmarks

```bash
./build/benchmarks/bench_orderbook --benchmark_repetitions=20
```

### Run Tests

```bash
./build/tests/tests --gtest_color=yes
```

---

## Key Design Decisions

Full rationale lives in [`decision/`](decision/).

### 1. FlatMap — O(1) Best-Price Lookup

A `std::map<Price, PriceLevel>` gives **O(log N)** for best-price access (the most critical hot-path operation). We replace it with a `heap array[MAX_PRICE]` + a **64-word bitmap**. The best price is a single `_BitScan` instruction on the bitmap — **O(1) always**.

```cpp
// FlatMap: activate a price level and update m_best in O(1)
T& activate(Price p) noexcept {
    _set(p);                              // set bit in bitmap
    if constexpr (IsBid)
        if (ip > m_best) m_best = ip;    // O(1) max update
    else
        if (m_best < 0 || ip < m_best) m_best = ip; // O(1) min update
    return m_data[p];
}
```

### 2. Memory Pool — Zero `malloc` on Hot Path

`MemoryPool<OrderNode, 100000>` pre-allocates a contiguous slab at startup. `alloc()` / `free()` are O(1) stack operations on a free-list threaded through the slab itself — using the same `next` field that the PriceLevel queue uses when the slot is live.

### 3. Pass-by-Value for `addOrder`

Benchmarks showed ~2× throughput improvement passing `Order` by value vs. `const Order&`. The compiler can pass small structs in registers and avoids a load from the caller's stack frame.

### 4. Backward-Shift Deletion in `OrderMap`

Linear-probe hash tables typically use "tombstone" slots for deletion, which degrade lookup over time. We use **backward-shift deletion** — sliding entries back into vacated slots to maintain probe chain integrity. No tombstones, no rehash needed.

### 5. SPSC Queue — Lock-Free Inter-Thread Communication

The `SPSCQueue<T, CAP>` uses two unwrapped monotonically-increasing indices. The full/empty checks use simple subtraction (`write - read >= CAP` / `read == write`), avoiding the off-by-one errors of the modulo-wrap approach. Each index lives on a dedicated cache line to eliminate **false sharing** between the producer and consumer. The `SPSC_PAUSE()` macro emits a CPU yield hint (`REP NOP` on x86, `yield` on ARM) in all busy-wait spin loops.

### 6. TCP_NODELAY on Client Sockets

All accepted client TCP sockets have Nagle's algorithm disabled (`TCP_NODELAY`). Without this, the OS would buffer small execution report packets (32 bytes each) for up to **200 ms** waiting to batch them. With `TCP_NODELAY`, reports are sent immediately upon `send()`.

### 7. Debug-Only Integrity Tracking

`totalOrdersAdded` and `currentOrderCount` are `static` members wrapped in `#ifndef NDEBUG`. They are **completely absent** in Release builds (zero binary overhead), but give strong consistency guarantees during testing.

---

## Project Roadmap & Future Scope

### Completed in V2

* **Lock-Free Inbound Queue:** Implemented a cache-aligned, Vyukov-style Single-Producer Single-Consumer (`SPSCQueue`) bridging the Gateway thread and the Engine matching thread with zero mutex contention. Fixed the full-check to use correct unwrapped-index subtraction arithmetic. Added `alignas(64)` to all three cache lines (write index, read index, buffer).
* **CPU Pause Hints:** Added `SPSC_PAUSE()` macro (cross-platform: `_mm_pause` on x86/MSVC, `__builtin_ia32_pause` on GCC/Clang x86, `yield` on ARM) to all spin-wait loops — engine idle loop, gateway back-pressure push loop. Reduces false-sharing pressure and power consumption.
* **TCP_NODELAY:** Disabled Nagle's algorithm on all accepted client sockets to eliminate the 200 ms batching delay on small execution report packets.
* **Single-Recv per Message:** Fixed the inbound message parsing from a two-`recv()` pattern (1 byte + remainder) to a single `recv()` with `MSG_WAITALL`, halving the syscall count per inbound message.
* **Dual Gateway Architecture:**
  * `OrderGateway`: TCP server supporting both **thread-per-connection** and **epoll** (`__linux__` edge-triggered) I/O modes.
  * `MarketGateway`: UDP multicast broadcaster with a dedicated background I/O thread.
* **Static Dispatch:** Decoupled both gateways from `TradeListener` inheritance. Fill events are dispatched via `GatewayDispatcher` (non-virtual, inline) to avoid vtable overhead on the matching loop.
* **Engine Command Envelope:** Routed `ADD`, `CANCEL`, and `MODIFY` actions safely through the lock-free queue using an `EngineCmd` tagged union.
* **Portability:** MSVC-compatible bitwise intrinsics (`_BitScanForward64` / `_BitScanReverse64`). Fixed the circular-interval shift deletion algorithm in `OrderMap`.

---

### Future Scope (V3 Roadmap)

#### A. Lock-Free Outbound Queue for Execution Reports

Currently, the Engine Thread calls `onTrade()` which acquires `m_socket_mutex` and calls the blocking `send()` syscall. This is acceptable for V2 (fill rates are much lower than submission rates) but becomes a bottleneck at extreme throughput.

**Design:**
1. Add an `SPSCQueue<WireExecReport, 65536> m_outbound_queue` to `OrderGateway`.
2. In `onTrade()` (Engine Thread): format `WireExecReport` and `push()` into the outbound queue. **Zero locks, zero syscalls.**
3. Spawn a dedicated **Gateway Outbound Thread** in `OrderGateway::run()` that drains the outbound queue, looks up the socket (no lock needed — only this thread reads the map now), and calls `send()`.

**Result:** The Engine Thread never touches a mutex or a network socket. Latency of `onTrade()` drops from hundreds of nanoseconds (mutex + syscall) to ~10 ns (SPSC push).

#### B. Stateful Execution Reports (`leaves_qty` & `EXEC_PARTIAL`)

Currently, fill notifications default to `EXEC_FILL` with `leaves_qty = 0`. The engine does not track per-order remaining volume at the gateway level.

**Scope:** Extend the `m_order_to_socket` entry to a struct `{socket_fd, leaves_qty}`. The outbound queue approach (see A) makes this natural: the gateway-owned outbound thread can compute accurate `leaves_qty` before sending.

#### C. Engine-Level Acknowledgments (`EXEC_ACK` & `EXEC_CANCEL_ACK`)

Clients receive no confirmation when an order is accepted as resting in the book, or when a cancel/modify succeeds. This violates standard FIX/exchange protocol expectations.

**Scope:** Extend `TradeListener` into a comprehensive `OrderBookListener` interface:
```cpp
class OrderBookListener {
    virtual void onTrade(const Trade& t) noexcept = 0;
    virtual void onOrderAccepted(OrderId id) noexcept = 0;
    virtual void onOrderCancelled(OrderId id) noexcept = 0;
    virtual void onOrderModified(OrderId id) noexcept = 0;
};
```
These callbacks push into the Outbound Queue (from A) alongside fill reports.

#### D. Hot/Cold Order Data Split

The `Order` struct currently contains both hot data (`price`, `quantity`, `side` — touched on every match) and cold data (`id`, timestamp — touched only on cancel/modify). Co-locating them wastes L1 cache lines during the tight matching loop.

**Scope:** Split into:
- **Hot struct** `{price, quantity, side}` — stored in the MemoryPool slab, accessed on every tick.
- **Cold struct** `{id, cl_ord_id, timestamp}` — stored in a separate parallel array, accessed only on cancel/modify.

#### E. Multi-Instrument Support

Currently a single `OrderBook` instance handles one instrument. Real exchanges route by symbol.

**Scope:** Replace the single `OrderBook` with an `InstrumentRouter` map `{InstrumentId → OrderBook*}`. The `EngineCmd` gains an `instrument_id` field. The Engine Thread dispatches to the correct book. Each book retains its own `MemoryPool`, `FlatMap`, and `TradeListener`.

#### F. Binary Protocol Standardization (SBE / FIX)

The current custom wire protocol (fixed-size packed structs) is efficient but not interoperable with standard exchange clients.

**Scope:** Transition wire structs to **Simple Binary Encoding (SBE)** or **FIX/FAST** for compatibility with off-the-shelf trading software and simulators.

#### G. Persistent Order Audit Log

No durable record of order lifecycle events exists. This is required for regulatory compliance.

**Scope:** Add a lock-free `SPSCQueue<AuditEvent>` draining to a dedicated disk-write thread. The Engine Thread appends events (order accepted, filled, cancelled) without blocking the matching loop. Uses `O_DIRECT` + aligned writes for kernel-bypass disk I/O.

---

## Project Structure

```
OrderMatcher/
├── CMakeLists.txt              # Top-level build
├── README.md
│
├── orderbook/                  # Core library (liborderbook)
│   ├── CMakeLists.txt
│   ├── include/
│   │   ├── types.hpp           # Primitive type aliases, FORCE_INLINE, CAPACITY
│   │   ├── order.hpp           # Order struct + IntrusiveHook (dual-purpose free/queue link)
│   │   ├── memory_pool.hpp     # Fixed slab allocator (O(1) alloc/free, zero malloc)
│   │   ├── order_map.hpp       # Linear-probe hash map (backward-shift deletion)
│   │   ├── priceLevel.hpp      # Per-price intrusive FIFO queue
│   │   ├── flat_map.hpp        # Bitmap-indexed price→PriceLevel array (O(1) best-price)
│   │   ├── trade.hpp           # Trade struct + TradeListener interface
│   │   ├── orderBook.hpp       # Public API: addOrder / deleteOrder / modifyOrder
│   │   └── spsc_queue.hpp      # Lock-free SPSC ring buffer + EngineCmd + SPSC_PAUSE()
│   └── src/
│       ├── orderBook.cpp       # Matching logic (_addBidOrder / _addAskOrder)
│       └── utility.cpp         # printBook()
│
├── gateway/                    # Network gateway layer
│   ├── include/
│   │   ├── order_gateway.hpp   # TCP inbound server + exec report sender
│   │   ├── market_gateway.hpp  # UDP multicast market data publisher
│   │   └── wire_protocol.hpp   # Packed wire structs (WireNewOrder, WireExecReport, etc.)
│   └── src/
│       ├── order_gateway.cpp   # TCP accept/recv loop, session management
│       └── market_gateway.cpp  # UDP multicast send, SPSC internal queue
│
├── engine/                     # Engine runner (glue layer)
│   ├── include/
│   │   └── engine_runner.hpp   # EngineRunner + GatewayDispatcher
│   └── src/
│       └── engine_runner.cpp   # Thread orchestration: gateway, engine, market-data I/O
│
├── benchmarks/                 # Google Benchmark suite
│   ├── CMakeLists.txt
│   ├── BenchmarkHelpers.hpp
│   └── bench_orderbook.cpp
│
├── tests/                      # Google Test suite
│   ├── CMakeLists.txt
│   └── tests.cpp
│
├── src/
│   └── main.cpp                # Interactive CLI demo (7 modes)
│
└── decision/                   # Engineering decision log
    ├── design_decisions.md
    ├── aliasing.md
    ├── structural_binding.md
    ├── volume_tracking.md
    ├── matching_loop_branching.md
    └── learnings.md
```

---

## Testing

The test suite covers:

| Category | Tests |
|---|---|
| Add | Single bid, single ask, multiple same price, multiple price levels |
| Delete | Non-existent, existing, double-delete, partial delete, level cleanup |
| Modify | Non-existent, qty reduce (in-place), price change (cancel-replace), qty increase |
| Matching | Full match, partial match (maker survives), no match, FIFO priority |
| Concurrency | SPSC queue producer/consumer correctness under concurrent load |

```bash
./build/tests/tests --gtest_color=yes
```

---

## License

MIT License — see [LICENSE](LICENSE).