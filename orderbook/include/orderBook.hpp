#pragma once

#include <cstdint>
#include <optional>
#include "order_map.hpp"     // replace <unordered_map> // AI implemented 
#include "order.hpp"
#include "types.hpp"
#include "priceLevel.hpp"
#include "memory_pool.hpp"
#include "flat_map.hpp"      // replaces <map>
#include "trade.hpp"         // Trade struct + TradeListener interface

class OrderBook {
public:
    using BidMap = FlatMap<PriceLevel, true>;    // highest-price-first
    using AskMap = FlatMap<PriceLevel, false>;   // lowest-price-first

private:
    BidMap m_bids;
    AskMap m_asks;
    MemoryPool<OrderNode, CAPACITY> m_orderPool;
    OrderMap                        m_orderMap;

    // Registered listener — nullptr means no callbacks (tests / benchmarks).
    // The engine is single-threaded, so this needs no synchronisation.
    TradeListener* m_listener{nullptr};
    uint64_t       m_next_trade_id{1};   // engine-assigned, monotonically increasing

    void _addBidOrder(Order& order);
    void _addAskOrder(Order& order);

    // Returns and increments the trade counter.
    FORCE_INLINE uint64_t _nextTradeId() noexcept { return m_next_trade_id++; }

public:
    // listener defaults to nullptr — safe for tests and benchmarks.
    explicit OrderBook(TradeListener* listener = nullptr) noexcept
        : m_listener(listener) {}

    #ifndef NDEBUG
    static uint64_t totalOrdersAdded;
    static uint64_t currentOrderCount;
    #endif

    FORCE_INLINE const BidMap& getBidBook() const { return m_bids; }
    FORCE_INLINE const AskMap& getAskBook() const { return m_asks; }

    FORCE_INLINE void addOrder(Order order) {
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
    [[nodiscard]] std::optional<OrderId> modifyOrder(OrderId orderId, Price newPrice, Volume newVolume);

    void printBook() const;

    void clear() {
        m_bids.clear();
        m_asks.clear();
        m_orderMap.clear();
        m_orderPool.reset();
    }

    // In MemoryPool — already have m_active_count tracked
    [[nodiscard]] size_t active() const noexcept { 
        return m_orderPool.active(); 
    }

    ~OrderBook(){
        clear();
    }
    
};