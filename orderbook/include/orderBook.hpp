#pragma once

// Standard Libraries
#include <cstdint> // For strict width integer types
#include <iostream>
#include <map>
#include <list>
#include <optional>
#include <unordered_map>
#include "order.hpp"

class OrderBook{
    using OrderId = uint64_t;
    using Price = uint32_t;
    using Volume = uint32_t;

    private :
        std::map<Price, std::list<Order>, std::greater<Price>> m_bids;
        std::map<Price, std::list<Order>> m_asks;

        std::unordered_map<uint64_t, std::list<Order>::iterator> m_orderMap;

        void _printBook();
        void _addBidOrder(Order order);
        void _addAskOrder(Order order);
    public :

        #ifndef NDEBUG
        static uint64_t totalOrdersAdded;
        static uint64_t currentOrderCount;
        #endif

        const std::map<Price, std::list<Order>, std::greater<Price>>& getBidBook() const { return m_bids; }
        const std::map<Price, std::list<Order>>& getAskBook() const { return m_asks; }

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
        }

        // We will implement it later
        // void matchOrders();
};