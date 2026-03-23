#pragma once

// Standard Libraries
#include <cstdint> // For strict width integer types
#include <map>
#include <optional>
#include <unordered_map>
#include "order.hpp"
#include "types.hpp"
#include "priceLevel.hpp"
#include "memory_pool.hpp"

class OrderBook{

    using BidMap = std::map<Price, PriceLevel, std::greater<Price>>;
    using AskMap = std::map<Price, PriceLevel>;

    private :
        BidMap m_bids;
        AskMap m_asks;
        MemoryPool<OrderNode, CAPACITY> m_orderPool;

        std::unordered_map<OrderId, OrderIdx> m_orderMap;

        void _addBidOrder(Order& order);
        void _addAskOrder(Order& order);
    public :

        #ifndef NDEBUG
        static uint64_t totalOrdersAdded;
        static uint64_t currentOrderCount;
        #endif

        FORCE_INLINE const BidMap& getBidBook() const { return m_bids; }
        FORCE_INLINE const AskMap& getAskBook() const { return m_asks; }

        void addOrder(Order order){
            
            #ifndef NDEBUG
            totalOrdersAdded++;
            currentOrderCount++;
            #endif

            if(order.side == OrderSide::BUY){
                _addBidOrder(order);
            }
            else if(order.side == OrderSide::SELL){
                _addAskOrder(order);
            }
        }

        std::optional<OrderId> deleteOrder(OrderId orderId);
        std::optional<OrderId> modifyOrder(OrderId orderId, Price price, Volume volume);
        
        void printBook () const;

        void clear() {
            m_bids.clear();
            m_asks.clear();
            m_orderMap.clear();
            m_orderPool.reset();

            #ifndef NDEBUG
            totalOrdersAdded = 0;
            currentOrderCount = 0;
            #endif
        }

        // In MemoryPool — already have m_active_count tracked
        [[nodiscard]] size_t active() const noexcept { 
            return m_orderPool.active(); 
        }


        // We will implement it later
        // void matchOrders();
};