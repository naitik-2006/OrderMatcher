#pragma once

#include "types.hpp"
#include <cstdint>
#include <concepts>
#include <memory>
#include "priceLevel.hpp"

// Concept: any T stored in FlatMap must support reset().
template<typename T>
concept Resettable = requires(T t) { t.reset(); };

#ifdef _MSC_VER
#include <intrin.h>
FORCE_INLINE static uint32_t _bsf64(uint64_t x) noexcept {
    unsigned long index;
    _BitScanForward64(&index, x);
    return static_cast<uint32_t>(index);
}
FORCE_INLINE static uint32_t _bsr64(uint64_t x) noexcept {
    unsigned long index;
    _BitScanReverse64(&index, x);
    return static_cast<uint32_t>(index);
}
#else
FORCE_INLINE static uint32_t _bsf64(uint64_t x) noexcept {
    return static_cast<uint32_t>(__builtin_ctzll(x));
}
FORCE_INLINE static uint32_t _bsr64(uint64_t x) noexcept {
    return 63u - static_cast<uint32_t>(__builtin_clzll(x));
}
#endif

// Friend policy:
//   OrderBook is a friend so it can directly touch m_data and m_mask
//   without going through accessor functions no hidden call overhead.
template<Resettable T, bool IsBid, uint32_t MAX_PRICE = 20000u>
class FlatMap {

    friend class OrderBook;
    static constexpr uint32_t WORDS = (MAX_PRICE + 63u) / 64u;

    std::unique_ptr<T[]> m_data;       // heap slab: m_data[price] = T
    uint64_t m_mask[WORDS]{};          // 1 bit per price — is this level active?
    int32_t  m_best{-1};               // O(1) top-of-book cache, -1 = empty

    FORCE_INLINE void _set  (uint32_t p) noexcept { 
        m_mask[p >> 6] |=  (1ULL << (p & 63u)); 
    }
    FORCE_INLINE void _clear(uint32_t p) noexcept { 
        m_mask[p >> 6] &= ~(1ULL << (p & 63u)); 
    }
    FORCE_INLINE bool _test (uint32_t p) const noexcept {
        return !!( (m_mask[p >> 6] >> (p & 63u)) & 1u );
    }

    // Scan forward (low → high): find lowest set bit >= p.
    FORCE_INLINE int32_t _scan_up(uint32_t p) const noexcept {
        if (p >= MAX_PRICE) return -1;
        const uint32_t w = p >> 6, b = p & 63u;
        const uint64_t masked = m_mask[w] >> b;
        if (masked) return static_cast<int32_t>((w << 6) + b + _bsf64(masked));
        for (uint32_t i = w + 1; i < WORDS; ++i)
            if (m_mask[i]) return static_cast<int32_t>((i << 6) + _bsf64(m_mask[i]));
        return -1;
    }

    // Scan backward (high → low): find highest set bit <= p.
    FORCE_INLINE int32_t _scan_down(uint32_t p) const noexcept {
        const uint32_t w = p >> 6, b = p & 63u;
        const uint64_t masked = m_mask[w] & ((b < 63u) ? ((2ULL << b) - 1u) : UINT64_MAX);
        if (masked) return static_cast<int32_t>((w << 6) + _bsr64(masked));
        for (int32_t i = static_cast<int32_t>(w) - 1; i >= 0; --i)
            if (m_mask[i]) return static_cast<int32_t>((static_cast<uint32_t>(i) << 6) + _bsr64(m_mask[i]));
        return -1;
    }

    // Advance one step in the iteration direction.
    FORCE_INLINE int32_t _next(uint32_t p) const noexcept {
        if constexpr (IsBid) return (p > 0u) ? _scan_down(p - 1u) : -1;
        else                  return _scan_up(p + 1u);
    }

public :
    FlatMap() : m_data(new T[MAX_PRICE]) {}

    FlatMap(const FlatMap&) = delete;
    FlatMap& operator=(const FlatMap&) = delete;

    FlatMap(FlatMap&&) = default;
    FlatMap& operator=(FlatMap&&) = default;

// Iterator Stuff mainly to add the funcitonality of the map (most of this is not used)
public :
    class Iterator {
        friend class FlatMap;
        friend class OrderBook;

        FlatMap* m_map;
        int32_t  m_p; // -1 = end

        FORCE_INLINE Iterator(FlatMap* m, int32_t p) noexcept : m_map(m), m_p(p) {}

    public:
        FORCE_INLINE bool valid() const noexcept { return m_p >= 0; }
        FORCE_INLINE Price price() const noexcept { return static_cast<Price>(m_p); }
        FORCE_INLINE T& level() const noexcept { return m_map->m_data[m_p]; } 

        FORCE_INLINE Iterator& operator++() noexcept {
            if (m_p >= 0) m_p = m_map->_next(static_cast<uint32_t>(m_p));
            return *this;
        }

        FORCE_INLINE Iterator operator++(int) noexcept {
            Iterator tmp = *this;
            ++(*this);
            return tmp;
        }

        FORCE_INLINE bool operator!=(const Iterator& o) const noexcept { 
            return m_p != o.m_p; 
        }
        FORCE_INLINE bool operator==(const Iterator& o) const noexcept { 
            return m_p == o.m_p; 
        }
    };

    class ConstIterator {
        friend class FlatMap;
        friend class OrderBook;

        const FlatMap* m_map;
        int32_t        m_p;

        FORCE_INLINE ConstIterator(const FlatMap* m, int32_t p) noexcept : m_map(m), m_p(p) {}

    public:
        FORCE_INLINE bool valid() const noexcept { return m_p >= 0; }
        FORCE_INLINE Price price() const noexcept { return static_cast<Price>(m_p); }
        FORCE_INLINE const T& level() const noexcept { return m_map->m_data[m_p]; }

        FORCE_INLINE ConstIterator& operator++() noexcept {
            if (m_p >= 0) m_p = m_map->_next(static_cast<uint32_t>(m_p));
            return *this;
        }

        FORCE_INLINE ConstIterator operator++(int) noexcept {
            ConstIterator tmp = *this;
            ++(*this);
            return tmp;
        }

        FORCE_INLINE bool operator!=(const ConstIterator& o) const noexcept { return m_p != o.m_p; }
        FORCE_INLINE bool operator==(const ConstIterator& o) const noexcept { return m_p == o.m_p; }
    };
    
    FORCE_INLINE Iterator begin() noexcept { return {this, m_best}; }
    FORCE_INLINE Iterator end()   noexcept { return {this, -1};     }
    
    FORCE_INLINE ConstIterator begin() const noexcept { return {this, m_best}; }
    FORCE_INLINE ConstIterator end()   const noexcept { return {this, -1};     }
    
    FORCE_INLINE bool empty() const noexcept { return m_best == -1; }

    Iterator find(Price p) noexcept {
        if (p < MAX_PRICE && _test(p)) return {this, static_cast<int32_t>(p)};
        return end();
    }

    ConstIterator find(Price p) const noexcept {
        if (p < MAX_PRICE && _test(p)) return {this, static_cast<int32_t>(p)};
        return end();
    }

public :
    // Activate price slot, update m_best if this is a new top-of-book. O(1).
    FORCE_INLINE T& activate(Price p) noexcept {
        _set(p);
        const int32_t ip = static_cast<int32_t>(p);
        if constexpr (IsBid) {
            // BID: higher price is better
            if (ip > m_best) m_best = ip;
        } else {
            // ASK: lower price is better. Use m_best == -1 as "unset" sentinel.
            if (m_best < 0 || ip < m_best) m_best = ip;
        }
        return m_data[p];
    }

    // Unchecked raw access — used when the price level is known to exist
    FORCE_INLINE T& get(Price p) noexcept { 
        return m_data[p]; 
    }

    // Erase by iterator. m_best re-scans only when the best price is erased.
    FORCE_INLINE Iterator erase(Iterator it) noexcept {
        const uint32_t p = static_cast<uint32_t>(it.m_p);
        _clear(p);
        m_data[p].reset();
        const int32_t next = _next(p);
        if (it.m_p == m_best) m_best = next;  // O(scan) only when best is removed
        return {this, next};
    }

    // Erase by price. O(1) + O(scan) if erasing best.
    FORCE_INLINE void erase(Price p) noexcept {
        _clear(p);
        m_data[p].reset();
        if (static_cast<int32_t>(p) == m_best) m_best = _next(p);
    }

    T& operator[](Price p) noexcept {
        return activate(p);
    }

    void clear() noexcept {
        for (int32_t p = m_best; p != -1; p = _next(static_cast<uint32_t>(p))) {
            m_data[p].reset();
        }
        std::memset(m_mask, 0, sizeof(m_mask));
        m_best = -1;
    }

    ~FlatMap() = default;
};

using BidMap = FlatMap<class PriceLevel, true>;
using AskMap = FlatMap<class PriceLevel, false>;