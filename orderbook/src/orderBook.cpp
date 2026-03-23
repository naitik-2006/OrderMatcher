#include <cassert>
#include "order.hpp"
#include "orderBook.hpp"

#ifndef NDEBUG
uint64_t OrderBook::totalOrdersAdded = 0;
uint64_t OrderBook::currentOrderCount = 0;
#endif

void OrderBook::_addBidOrder(Order& order){
    while(order.quantity > 0 && !m_asks.empty()){
        auto &[best_ask_price, price_level] = *m_asks.begin();
        
        if(order.price < best_ask_price){
            break;
        }

        while(order.quantity > 0 && !price_level.isEmpty()){
            // Get referenct to the oldest order (Price-Time Priority)
            OrderIdx headIdx = price_level.head();
            auto &best_ask_order = m_orderPool[headIdx];
            Volume traded_quantity = std::min(order.quantity, best_ask_order.quantity);
            
            // Execute the trade
            order.quantity -= traded_quantity;
            best_ask_order.quantity -= traded_quantity;
            
            // Clean up the book if the order is fully filled
            if(best_ask_order.quantity == 0){
                m_orderMap.erase(best_ask_order.id);
                
                #ifndef NDEBUG
                    currentOrderCount--;
                #endif
                
                price_level.deleteOrder(m_orderPool);
                m_orderPool.free(headIdx);
            }
        }

        if(price_level.isEmpty()){
            m_asks.erase(m_asks.begin());
        }
    }

    if(order.quantity > 0){
        // Allocate a slot in the pool
        OrderIdx newIdx = m_orderPool.alloc();
        if(newIdx == INVALID_INDEX){
             // Handle pool exhaustion (For now just return)
             return;
        }
        
        m_orderPool[newIdx] = order;

        // Push the order into the price level
        m_bids[order.price].addOrder(newIdx, m_orderPool);
        
        // Insert into the map for O(1) orderId -> OrderIdx lookup
        m_orderMap[order.id] = newIdx;
    } else {
        #ifndef NDEBUG
            currentOrderCount--;
        #endif
    }
}

void OrderBook::_addAskOrder(Order& order){
    while(order.quantity > 0 && !m_bids.empty()){
        auto &[best_bid_price, price_level] = *m_bids.begin();
        
        if(order.price > best_bid_price){
            break;
        }
        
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

        if(price_level.isEmpty()){
            m_bids.erase(m_bids.begin());
        }
    }
    
    if(order.quantity > 0){
        // Allocate a slot in the pool
        OrderIdx newIdx = m_orderPool.alloc();
        if(newIdx == INVALID_INDEX){
             return;
        }
        
        m_orderPool[newIdx] = order; // Copy order data
        
        // Push the order into the price level
        m_asks[order.price].addOrder(newIdx, m_orderPool);
        
        // Insert into the map for O(1) orderId -> OrderIdx lookup
        m_orderMap[order.id] = newIdx;
    } else {
        #ifndef NDEBUG
            currentOrderCount--;
        #endif
    }
}

std::optional<OrderId> OrderBook::deleteOrder(OrderId orderId){
    auto it = m_orderMap.find(orderId);
    if(it == m_orderMap.end()){
        return std::nullopt;
    }

    OrderIdx idx = it->second;
    auto &node = m_orderPool[idx];
    Price price = node.price;
    
    if(node.side == OrderSide::BUY){
        auto &price_level = m_bids[price];
        price_level.deleteOrder(idx, m_orderPool);
        
        if(price_level.isEmpty()){
            m_bids.erase(price);
        }
    }
    else{
        auto &price_level = m_asks[price];
        price_level.deleteOrder(idx, m_orderPool);
        
        if(price_level.isEmpty()){
            m_asks.erase(price);
        }
    }
    
    m_orderPool.free(idx);
    m_orderMap.erase(it);
    
    #ifndef NDEBUG
        currentOrderCount--;
    #endif

    return orderId;
}

std::optional<OrderId> OrderBook::modifyOrder(OrderId orderId, Price newPrice, Volume newVolume){
    auto it = m_orderMap.find(orderId);
    if(it == m_orderMap.end()){
        return std::nullopt; 
    }
    
    OrderIdx idx = it->second;
    auto &node = m_orderPool[idx];
    
    if(node.price != newPrice || newVolume > node.quantity){
        // Price change or volume increase requires re-ordering (loses priority)
        auto &price_level = m_bids[node.price];
        price_level.deleteOrder(idx, m_orderPool);

            node.price = newPrice;
            node.quantity = newVolume;
        auto &nprice_level = m_bids[newPrice];

        nprice_level.m_orderCount++;
        nprice_level.m_totalVolume += newVolume;
        
        node.prev = nprice_level.m_tail;
        node.next = INVALID_INDEX;

        if(nprice_level.m_tail != INVALID_INDEX) {
            m_orderPool[nprice_level.m_tail].next = idx;
                }

        if(nprice_level.m_head == INVALID_INDEX){
            nprice_level.m_head = idx;
        }
    }
    else{
        // Volume decrease or same volume: keep priority
        node.quantity = newVolume;
    }
    return orderId;
}