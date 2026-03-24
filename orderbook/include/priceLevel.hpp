#pragma once

#include "order.hpp"
#include "types.hpp"
#include "memory_pool.hpp"

class OrderBook;

class PriceLevel{
    using OrderPool = MemoryPool<OrderNode, CAPACITY>;
    friend class OrderBook;

private:
    OrderIdx m_head{INVALID_INDEX};
    OrderIdx m_tail{INVALID_INDEX};
    Volume   m_totalVolume{0};
    uint32_t m_orderCount{0};

public:
    // Default constructor — FlatMap pre-allocates all levels as empty.
    PriceLevel() = default;

    // Copy is dangerous (shallow copy of pool indices), so delete it.
    PriceLevel(const PriceLevel&)            = delete;
    PriceLevel& operator=(const PriceLevel&) = delete;

    // Move semantics — needed by FlatMap::erase to reset a level.
    PriceLevel(PriceLevel&& other) noexcept
        : m_head(other.m_head), m_tail(other.m_tail),
          m_totalVolume(other.m_totalVolume), m_orderCount(other.m_orderCount)
    {
        other.m_head = other.m_tail = INVALID_INDEX;
        other.m_totalVolume = other.m_orderCount = 0;
    }

    PriceLevel& operator=(PriceLevel&& other) noexcept {
        if (this != &other) {
            m_head  = other.m_head;
            m_tail  = other.m_tail;
            m_totalVolume = other.m_totalVolume;
            m_orderCount  = other.m_orderCount;
            other.m_head = other.m_tail = INVALID_INDEX;
            other.m_totalVolume = other.m_orderCount = 0;
        }
        return *this;
    }

    FORCE_INLINE void reset() noexcept {
        m_head = m_tail = INVALID_INDEX;
        m_totalVolume = m_orderCount = 0;
    }

    FORCE_INLINE void addOrder(OrderIdx orderIdx, OrderPool& orderPool) noexcept{
        auto &new_node = orderPool[orderIdx];
        new_node.next = INVALID_INDEX;
        new_node.prev = m_tail;
        
        if (m_tail != INVALID_INDEX) { 
            orderPool[m_tail].next = orderIdx;
        }   

        if (m_head == INVALID_INDEX){
            m_head = orderIdx;
        } 
        
        m_tail = orderIdx;   
        m_totalVolume += new_node.quantity;
        m_orderCount++;
    }

    FORCE_INLINE void deleteOrder(OrderIdx orderIdx, OrderPool& orderPool) noexcept{
        auto &del_node = orderPool[orderIdx];

        if (del_node.prev == INVALID_INDEX){
            m_head = del_node.next;                    
        } else {
            orderPool[del_node.prev].next = del_node.next;  
        }
        
        if (del_node.next == INVALID_INDEX) {
            m_tail = del_node.prev;                   
        } else {
            orderPool[del_node.next].prev = del_node.prev;   
        } 
        
        m_totalVolume -= del_node.quantity;
        m_orderCount--;
    }

    // Head-only deletion — used during order matching for O(1) front dequeue.
    FORCE_INLINE void deleteOrder(OrderPool& orderPool) noexcept{
        Order& head_node = orderPool[m_head];
        m_head = head_node.next;

        if (m_head == INVALID_INDEX) {
            // List is now empty
            m_tail = INVALID_INDEX; 
        } else {
            orderPool[m_head].prev = INVALID_INDEX;
        }

        m_totalVolume -= head_node.quantity;
        m_orderCount--;
    }

    FORCE_INLINE bool isEmpty() const noexcept { 
        return m_orderCount == 0;  
    }
    
    FORCE_INLINE OrderIdx head() const noexcept { 
        return m_head;              
    }
    
    FORCE_INLINE OrderIdx tail() const noexcept { 
        return m_tail;              
    }
    
    FORCE_INLINE Volume totalVolume() const noexcept { 
        return m_totalVolume;       
    }

    FORCE_INLINE uint32_t orderCount()  const noexcept { 
        return m_orderCount;        
    }

    FORCE_INLINE void reduceVolume(Volume delta) noexcept {
        m_totalVolume -= delta;
    }
};