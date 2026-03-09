#include <cassert>
#include "order.hpp"
#include "orderBook.hpp"

void OrderBook::_addAskOrder(const Order& order){
    assert(order.side == OrderSide::SELL);
    asks[order.price].push_back(order);
}

void OrderBook::_addBidOrder(const Order& order){
    assert(order.side == OrderSide::BUY);
    bids[order.price].push_back(order);
}
