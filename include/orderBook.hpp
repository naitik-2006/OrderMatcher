#pragma once

// Standard Libraries
#include <cstdint> // For strict width integer types
#include <iostream>
#include <map>
#include <list>
#include <order.hpp>

class OrderBook{
    private :
        std::map<uint32_t, std::list<Order>, std::greater<uint32_t>> bids;
        std::map<uint32_t, std::list<Order>> asks;
        void _printBook();
        void _addBidOrder(const Order& order);
        void _addAskOrder(const Order& order);
    public :
        void addOrder(const Order& order){
            if(order.side == OrderSide::BUY){
                _addBidOrder(order);
            }
            else if(order.side == OrderSide::SELL){
                _addAskOrder(order);
            }
        }
        void matchOrders();
};