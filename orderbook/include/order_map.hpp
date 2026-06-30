#pragma once
#include <vector>
#include <cstdint>
#include "types.hpp"

// OrderMap — A cache-friendly, flat, linear-probing hash table.=
class OrderMap {
    struct Slot {
        OrderId  id{0};
        OrderIdx idx{INVALID_INDEX};
    };
    
    std::vector<Slot> m_table;
    size_t m_mask;

    // Fast bit mixer (MurmurHash3 style) to distribute any ID evenly
    static FORCE_INLINE size_t hash_id(OrderId id) noexcept {
        uint64_t x = static_cast<uint64_t>(id);
        x ^= x >> 33;
        x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33;
        x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return static_cast<size_t>(x);
    }

public:
    // Default capacity 2^17 = 131,072 slots.
    // Must be a power of 2 for fast bitwise modulo (& m_mask).
    OrderMap(size_t reserve_pow2 = 131072) { 
        m_table.resize(reserve_pow2);
        m_mask = reserve_pow2 - 1;
    }

    FORCE_INLINE void insert(OrderId id, OrderIdx idx) noexcept {
        size_t pos = hash_id(id) & m_mask;
        while (m_table[pos].idx != INVALID_INDEX) {
            pos = (pos + 1) & m_mask;
        }
        m_table[pos] = {id, idx};
    }

    FORCE_INLINE OrderIdx find(OrderId id) const noexcept {
        size_t pos = hash_id(id) & m_mask;
        size_t start = pos;
        while (m_table[pos].idx != INVALID_INDEX ) {
            if (m_table[pos].id == id) return m_table[pos].idx;
            pos = (pos + 1) & m_mask;
            if(pos == start) break;
        }
        return INVALID_INDEX;
    }

    FORCE_INLINE void erase(OrderId id) noexcept {
        size_t curr = hash_id(id) & m_mask;
        while (m_table[curr].idx != INVALID_INDEX) {
            if (m_table[curr].id == id) {
                // Backward shift deletion (Robin Hood style deletion without tombstones)
                size_t next = (curr + 1) & m_mask;
                
                while (m_table[next].idx != INVALID_INDEX) {
                    size_t ideal = hash_id(m_table[next].id) & m_mask;
                    
                    // Circular check: Is the ideal slot of the element at 'next'
                    // in the circular interval (curr, next]?
                    // If it is, it cannot be shifted to 'curr' because that would
                    // move it before its ideal hashing position.
                    bool wrapped = next < curr;
                    bool in_forbidden_zone = wrapped
                        ? (ideal > curr || ideal <= next)
                        : (curr < ideal && ideal <= next);
                    
                    if (!in_forbidden_zone) {
                        m_table[curr] = m_table[next];
                        m_table[next].idx = INVALID_INDEX;
                        curr = next;
                    }
                    next = (next + 1) & m_mask;
                }
                m_table[curr].idx = INVALID_INDEX;
                return;
            }
            curr = (curr + 1) & m_mask;
        }
    }

    void clear() noexcept {
        for (auto& slot : m_table) {
            slot.idx = INVALID_INDEX;
        }
    }
};
