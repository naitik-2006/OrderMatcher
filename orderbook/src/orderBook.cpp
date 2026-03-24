#include <iostream>
#include "order.hpp"
#include "orderBook.hpp"

#ifndef NDEBUG
uint64_t OrderBook::totalOrdersAdded  = 0;
uint64_t OrderBook::currentOrderCount = 0;
#endif


void OrderBook::_addBidOrder(Order& order) {

    // Reason behind using pointer is, reference is indirectly using pointer
    // See decision/structural_binding.md for more detail
    auto ask_it = m_asks.begin();

    while (order.quantity > 0 && ask_it.valid() && order.price >= ask_it.price()) {

        PriceLevel& price_level = ask_it.level();
        while (order.quantity > 0 && !price_level.isEmpty()) {

            // Using the const variable, does not help here, just for safety
            const OrderIdx headIdx = price_level.head();
            Order& best_order = m_orderPool[headIdx];
            const Volume fill = std::min(order.quantity, best_order.quantity);

            order.quantity  -= fill;
            best_order.quantity -= fill;

            if (best_order.quantity == 0) {
                m_orderMap.erase(best_order.id);
                price_level.deleteOrder(m_orderPool); // O(1) head deletion
                m_orderPool.free(headIdx);
            }
        }

        if (price_level.isEmpty()) ask_it = m_asks.erase(ask_it);
    }

    if (order.quantity > 0) {
        const OrderIdx newIdx = m_orderPool.alloc();
        m_orderPool[newIdx] = order;
        m_bids.activate(order.price).addOrder(newIdx, m_orderPool);
        m_orderMap.insert(order.id, newIdx);
    } else {
        #ifndef NDEBUG
        currentOrderCount--;
        #endif
    }
}

void OrderBook::_addAskOrder(Order& order) {
    auto bid_it = m_bids.begin();
    
    while (order.quantity > 0 && bid_it.valid() && order.price <= bid_it.price()) {

        PriceLevel& price_level = bid_it.level();
        while(order.quantity > 0 && !price_level.isEmpty()){
            
            // Get referenct to the oldest order (Price-Time Priority)
            OrderIdx headIdx = price_level.head();
            auto &best_bid_order = m_orderPool[headIdx];
            Volume traded_quantity = std::min(order.quantity, best_bid_order.quantity);
            
            // Execute the trade
            order.quantity -= traded_quantity;
            best_bid_order.quantity -= traded_quantity;
            
            // Clean up the book if the order is fully filled
            if(best_bid_order.quantity == 0){
                m_orderMap.erase(best_bid_order.id);
                
                #ifndef NDEBUG
                currentOrderCount--;
                #endif
            
                price_level.deleteOrder(m_orderPool);
                m_orderPool.free(headIdx);
            }
        }

        if (price_level.isEmpty()) bid_it = m_bids.erase(bid_it);
    }

    if (order.quantity > 0) {
        const OrderIdx newIdx = m_orderPool.alloc();
        m_orderPool[newIdx] = order;
        m_asks.activate(order.price).addOrder(newIdx, m_orderPool);
        m_orderMap.insert(order.id, newIdx);
    } else {
        #ifndef NDEBUG
        currentOrderCount--;
        #endif
    }
}

// ─────────────────────────────────────────────────────────────────────────────
std::optional<OrderId> OrderBook::deleteOrder(OrderId orderId) {
    const OrderIdx idx = m_orderMap.find(orderId);
    if (idx == INVALID_INDEX) {
        #ifndef NDEBUG
        std::cerr << "Delete : Order Id " << orderId << " already matched / not found\n";
        #endif
        return std::nullopt;
    }

    const Order& node = m_orderPool[idx];

    if (node.side == OrderSide::BUY) {
        auto price_it = m_bids.find(node.price);
        auto& price_level = price_it.level();
        price_level.deleteOrder(idx, m_orderPool);
        if (price_level.isEmpty()) m_bids.erase(price_it);
    } else {
        auto price_it = m_asks.find(node.price);
        auto& price_level = price_it.level();
        price_level.deleteOrder(idx, m_orderPool);
        if (price_level.isEmpty()) m_asks.erase(price_it);
    }

    m_orderPool.free(idx);
    m_orderMap.erase(orderId);

    #ifndef NDEBUG
    currentOrderCount--;
    #endif

    return orderId;
}

// ─────────────────────────────────────────────────────────────────────────────
std::optional<OrderId> OrderBook::modifyOrder(OrderId orderId, Price newPrice, Volume newVolume) {
    const OrderIdx idx = m_orderMap.find(orderId);
    if (idx == INVALID_INDEX) {
        #ifndef NDEBUG
        std::cerr << "Order Id " << orderId << " already matched / not found\n";
        #endif
        return std::nullopt; 
    }

    auto& node = m_orderPool[idx];

    const bool price_changed   = (node.price != newPrice);
    const bool volume_increase = (newVolume > node.quantity);

    if (price_changed || volume_increase) {
        // Re-insert: remove from old level, add to tail of new level
        deleteOrder(orderId);
        addOrder({orderId, newPrice, newVolume, node.side, node.type});
    } else {
        // In-place: volume decrease — keep time priority
        const Volume delta = node.quantity - newVolume;
        if (node.side == OrderSide::BUY)
            m_bids.find(node.price).level().reduceVolume(delta);
        else
            m_asks.find(node.price).level().reduceVolume(delta);
        node.quantity = newVolume;
    }

    return orderId;
}