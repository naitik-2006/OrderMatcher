#pragma once

#include "order.hpp"
#include "types.hpp"
#include "memory_pool.hpp"

class OrderBook;

class PriceLevel{
    using OrderPool = MemoryPool<OrderNode, CAPACITY>;
    friend class OrderBook;

    private :
        Price    m_price;
        OrderIdx m_head;
        OrderIdx m_tail;
        Volume   m_totalVolume;
        uint32_t m_orderCount;
    
    public :
        explicit PriceLevel(Price price = 0) : m_price(price), m_head(INVALID_INDEX), m_tail(INVALID_INDEX), m_totalVolume(0), m_orderCount(0) {}

        // Delete copy shallow copy is dangerous
        PriceLevel(const PriceLevel&) = delete;
        PriceLevel& operator=(const PriceLevel&) = delete;

        // Move semantics
        PriceLevel(PriceLevel&& other) noexcept :
            m_price(other.m_price),
            m_head(other.m_head),
            m_tail(other.m_tail),
            m_totalVolume(other.m_totalVolume),
            m_orderCount(other.m_orderCount)
        {
            other.m_head = INVALID_INDEX;
            other.m_tail = INVALID_INDEX;
            other.m_totalVolume = 0;
            other.m_orderCount = 0;
        }

        PriceLevel& operator=(PriceLevel&& other) noexcept {
            if(this != &other){
                m_price = other.m_price;
                m_head = other.m_head;
                m_tail = other.m_tail;
                m_totalVolume = other.m_totalVolume;
                m_orderCount = other.m_orderCount;

                other.m_head = INVALID_INDEX;
                other.m_tail = INVALID_INDEX;
                other.m_totalVolume = 0;
                other.m_orderCount = 0;
            }
            return *this;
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
        
        FORCE_INLINE void deleteOrder(OrderPool& orderPool) noexcept{
            auto &del_node = orderPool[m_head];
            
            m_head = del_node.next;                    
            
            if (del_node.next == INVALID_INDEX) {
                m_tail = del_node.prev;                   
            } else {
                orderPool[del_node.next].prev = del_node.prev;   
            } 

            m_totalVolume -= del_node.quantity;
            m_orderCount--;
        }

        FORCE_INLINE bool isEmpty() const noexcept { 
            return m_orderCount == 0;  
        }

        FORCE_INLINE Price price() const noexcept { 
            return m_price;             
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
};