#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include "types.hpp"

// OrderMap — A cache-friendly, flat, linear-probing hash table.=
class OrderMap {
    struct Slot {
        OrderId  id{0};
        OrderIdx idx{INVALID_INDEX};
    };
    
    std::vector<Slot> m_table;
    size_t m_mask;

    // Fast bit mixer (MurmurHash3 style) to distribute sequential IDs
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
    // Default capacity 2^18 = 262,144 slots.
    // For 100k active orders, this gives a 38% load factor (very few collisions).
    OrderMap(size_t reserve_pow2 = 262144) { 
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
        while (m_table[pos].idx != INVALID_INDEX) {
            if (m_table[pos].id == id) return m_table[pos].idx;
            pos = (pos + 1) & m_mask;
        }
        return INVALID_INDEX;
    }

    FORCE_INLINE void erase(OrderId id) noexcept {
        size_t pos = hash_id(id) & m_mask;
        while (m_table[pos].idx != INVALID_INDEX) {
            if (m_table[pos].id == id) {
                // Backward shift deletion to resolve linear clustering without tombstones
                m_table[pos].idx = INVALID_INDEX;
                size_t next_pos = (pos + 1) & m_mask;
                
                while (m_table[next_pos].idx != INVALID_INDEX) {
                    size_t ideal_pos = hash_id(m_table[next_pos].id) & m_mask;
                    // Check if current item should be shifted back
                    bool shift = (next_pos > pos) ? 
                        (ideal_pos <= pos || ideal_pos > next_pos) : 
                        (ideal_pos <= pos && ideal_pos > next_pos);
                    
                    if (shift) {
                        m_table[pos] = m_table[next_pos];
                        m_table[next_pos].idx = INVALID_INDEX;
                        pos = next_pos;
                    }
                    next_pos = (next_pos + 1) & m_mask;
                }
                return;
            }
            pos = (pos + 1) & m_mask;
        }
    }

    void clear() noexcept {
        for (auto& slot : m_table) {
            slot.idx = INVALID_INDEX;
        }
    }
};
