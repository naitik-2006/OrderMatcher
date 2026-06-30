#include <chrono>
#include <iostream>
#include "order.hpp"
#include "orderBook.hpp"

// Nanosecond timestamp — used only when a TradeListener is registered.
// Not called in benchmarks (listener == nullptr)
static FORCE_INLINE Timestamp _timestampNs() noexcept {
    using namespace std::chrono;
    return static_cast<Timestamp>(
        duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()
    );
}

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
            const OrderIdx headIdx = price_level.head();
            Order& best_order = m_orderPool[headIdx];

            if (order.quantity >= best_order.quantity) {
                const Volume  fill      = best_order.quantity;
                const OrderId maker_id  = best_order.id;      // capture before free
                const Price   exec_px   = ask_it.price();     // capture before erase
                order.quantity -= fill;

                if (m_listener) {
                    m_listener->onTrade({
                        _nextTradeId(), order.id, maker_id,
                        exec_px, fill, _timestampNs()
                    });
                }

                // Note: price_level.reduceVolume(fill) is INTENTIONALLY omitted here.
                // price_level.deleteOrder() automatically deducts the node's volume.
                // Doing it twice causes a double-subtraction integer underflow bug.
                m_orderMap.erase(maker_id);
                price_level.deleteOrder(m_orderPool); // O(1) head deletion
                m_orderPool.free(headIdx);
                #ifndef NDEBUG
                currentOrderCount--;
                #endif
            } else {
                const Price exec_px = ask_it.price();

                if (m_listener) {
                    m_listener->onTrade({
                        _nextTradeId(), order.id, best_order.id,
                        exec_px, order.quantity, _timestampNs()
                    });
                }

                best_order.quantity -= order.quantity;
                price_level.reduceVolume(order.quantity);
                order.quantity = 0;
            }
        }

        if (price_level.isEmpty()) ask_it = m_asks.erase(ask_it);
    }

    if (order.quantity > 0) {
        const OrderIdx newIdx = m_orderPool.alloc();
        m_orderPool[newIdx] = order;
        m_bids[order.price].addOrder(newIdx, m_orderPool);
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
            OrderIdx  headIdx   = price_level.head();
            Order&    best_order = m_orderPool[headIdx];

            if (order.quantity >= best_order.quantity) {
                const Volume  fill     = best_order.quantity;
                const OrderId maker_id = best_order.id;    // capture before free
                const Price   exec_px  = bid_it.price();   // capture before erase
                order.quantity -= fill;

                if (m_listener) {
                    m_listener->onTrade({
                        _nextTradeId(), order.id, maker_id,
                        exec_px, fill, _timestampNs()
                    });
                }

                // Note: price_level.reduceVolume(fill) is INTENTIONALLY omitted here.
                // price_level.deleteOrder() automatically deducts the node's volume.
                // Doing it twice causes a double-subtraction integer underflow bug.
                m_orderMap.erase(maker_id);
                #ifndef NDEBUG
                currentOrderCount--;
                #endif
                price_level.deleteOrder(m_orderPool);
                m_orderPool.free(headIdx);
            } else {
                const Price exec_px = bid_it.price();

                if (m_listener) {
                    m_listener->onTrade({
                        _nextTradeId(), order.id, best_order.id,
                        exec_px, order.quantity, _timestampNs()
                    });
                }

                best_order.quantity -= order.quantity;
                price_level.reduceVolume(order.quantity);
                order.quantity = 0;
            }
        }

        if (price_level.isEmpty()) bid_it = m_bids.erase(bid_it);
    }

    if (order.quantity > 0) {
        const OrderIdx newIdx = m_orderPool.alloc();
        m_orderPool[newIdx] = order;
        m_asks[order.price].addOrder(newIdx, m_orderPool);
        m_orderMap.insert(order.id, newIdx);
    } else {
        #ifndef NDEBUG
        currentOrderCount--;
        #endif
    }
}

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
        auto& price_level = m_bids.get(node.price);
        price_level.deleteOrder(idx, m_orderPool);
        if (price_level.isEmpty()) m_bids.erase(node.price);
    } else {
        auto& price_level = m_asks.get(node.price);
        price_level.deleteOrder(idx, m_orderPool);
        if (price_level.isEmpty()) m_asks.erase(node.price);
    }

    m_orderPool.free(idx);
    m_orderMap.erase(orderId);

    #ifndef NDEBUG
    currentOrderCount--;
    #endif

    return orderId;
}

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
        const OrderSide side = node.side;
        const OrderType type = node.type;
        deleteOrder(orderId);
        addOrder({orderId, newPrice, newVolume, side, type});
    } else {
        // In-place: volume decrease — keep time priority
        const Volume delta = node.quantity - newVolume;
        if (node.side == OrderSide::BUY)
            m_bids.get(node.price).reduceVolume(delta);
        else
            m_asks.get(node.price).reduceVolume(delta);
        node.quantity = newVolume;
    }

    return orderId;
}