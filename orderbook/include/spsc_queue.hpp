#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "types.hpp"
#include "order.hpp"

// SPSC_PAUSE — portable CPU spin-wait hint
#if defined(_MSC_VER)
    #include <intrin.h>
    #define SPSC_PAUSE() _mm_pause()
#elif defined(__x86_64__) || defined(__i386__)
    #define SPSC_PAUSE() __builtin_ia32_pause()
#elif defined(__aarch64__) || defined(__arm__)
    #define SPSC_PAUSE() __asm__ __volatile__("yield" ::: "memory")
#else
    #define SPSC_PAUSE() ((void)0)
#endif

template <typename T, size_t CAP>
class SPSCQueue {
    static_assert((CAP & (CAP - 1)) == 0, "CAP must be a power of 2");
    static constexpr size_t MASK = CAP - 1;

    alignas(64) std::atomic<size_t> m_read_idx{0};  // Written by consumer
    alignas(64) std::atomic<size_t> m_write_idx{0};  // Written by producer
    T m_buf[CAP]; // One should use the std::byte, but as here T is going to be order struct, so no heap allocation, that's why avoiding it

public:
    SPSCQueue()  = default;
    ~SPSCQueue() = default;

    // Non-copyable, non-movable — exactly one instance must be shared between
    // the two threads, usually as a global or passed by pointer/reference.
    SPSCQueue(const SPSCQueue&)            = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;

    bool push(const T& item) noexcept {
        const size_t curr_idx = m_write_idx.load(std::memory_order_relaxed);
        const size_t next_idx = curr_idx + 1;

        // If the queue is full, the next curr_idx will catch up to the head
        if ((next_idx & MASK) == (m_read_idx.load(std::memory_order_acquire) & MASK)) {
            return false;
        }

        m_buf[curr_idx & MASK] = item;
        m_write_idx.store(next_idx, std::memory_order_release);
        return true;
    }

    bool pop(T& out) noexcept {
        const size_t curr_idx = m_read_idx.load(std::memory_order_relaxed);

        // If head equals curr_idx, the queue is empty
        if (curr_idx == m_write_idx.load(std::memory_order_acquire)) {
            return false;
        }

        out = m_buf[curr_idx & MASK];
        m_read_idx.store(curr_idx + 1, std::memory_order_release);
        return true;
    }

    size_t size_approx() const noexcept {
        const size_t head = m_read_idx.load(std::memory_order_relaxed);
        const size_t curr_idx = m_write_idx.load(std::memory_order_relaxed);
        return curr_idx - head;
    }

    bool empty() const noexcept {
        return m_read_idx.load(std::memory_order_relaxed) ==
               m_write_idx.load(std::memory_order_relaxed);
    }
};

enum class EngineCmdType : uint8_t {
    ADD,
    CANCEL,
    MODIFY
};

struct EngineCmd {
    EngineCmdType type;
    Order order; // ADD uses all fields. CANCEL uses id. MODIFY uses id, price, qty.
};

using OrderQueue = SPSCQueue<EngineCmd, 65536>;
