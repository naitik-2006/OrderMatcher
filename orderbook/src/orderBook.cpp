#include <cassert>
#include "order.hpp"
#include "orderBook.hpp"

#ifndef NDEBUG
uint64_t OrderBook::totalOrdersAdded = 0;
uint64_t OrderBook::currentOrderCount = 0;
#endif

void OrderBook::_addBidOrder(Order order){
    while(order.quantity > 0 && !m_asks.empty()){
        auto &[best_ask_price, orders_queue] = *m_asks.begin();
        
        if(order.price < best_ask_price){
            break;
        }
        
        // Get the referenct to the oldest order (Price-Time Priority)
        auto &best_ask_order = orders_queue.front();
        uint32_t traded_quantity = std::min(order.quantity, best_ask_order.quantity);
        
        // Excecute the trade
        order.quantity -= traded_quantity;
        best_ask_order.quantity -= traded_quantity;
        
        // Clean up the book if the order is fully filled
        if(best_ask_order.quantity == 0){
            m_orderMap.erase(best_ask_order.id);
            
            #ifndef NDEBUG
                currentOrderCount--;
            #endif
            
            orders_queue.pop_front();
            if(orders_queue.empty()){
                m_asks.erase(best_ask_price);
            }
        }
    }
    if(order.quantity > 0){
        // 1. Push the order into the list
        m_bids[order.price].push_back(order);
        
        // 2. Capture the iterator of the element we just pushed
        auto new_order_iterator = std::prev(m_bids[order.price].end());
        
        // 3. Insert into the map
        m_orderMap[order.id] = new_order_iterator;
    } else {
        #ifndef NDEBUG
            currentOrderCount--;
        #endif
    }
}

void OrderBook::_addAskOrder(Order order){
    while(order.quantity > 0 && !m_bids.empty()){
        auto &[best_bid_price, orders_queue] = *m_bids.begin();
        
        if(order.price > best_bid_price){
            break;
        }
        
        // Get the referenct to the oldest order (Price-Time Priority)
        auto &best_bid_order = orders_queue.front();
        uint32_t traded_quantity = std::min(order.quantity, best_bid_order.quantity);
        
        // Excecute the trade
        order.quantity -= traded_quantity;
        best_bid_order.quantity -= traded_quantity;
        
        // Clean up the book if the order is fully filled
        if(best_bid_order.quantity == 0){
            m_orderMap.erase(best_bid_order.id);
            
            #ifndef NDEBUG
                currentOrderCount--;
            #endif
            
            orders_queue.pop_front();
            if(orders_queue.empty()){
                m_bids.erase(best_bid_price);
            }
        }
    }
    if(order.quantity > 0){
        // 1. Push the order into the list
        m_asks[order.price].push_back(order);
        
        // 2. Capture the iterator of the element we just pushed
        auto new_order_iterator = std::prev(m_asks[order.price].end());
        
        // 3. Insert into the map
        m_orderMap[order.id] = new_order_iterator;
    } else {
        #ifndef NDEBUG
            currentOrderCount--;
        #endif
    }
}

std::optional<OrderBook::OrderId> OrderBook::deleteOrder(OrderId orderId){
    auto it = m_orderMap.find(orderId);
    if(it == m_orderMap.end()){
        return std::nullopt;
    }

    auto list_it = it->second;
    Price price = list_it->price;
    
    if(list_it->side == OrderSide::BUY){
        m_bids[price].erase(list_it);
        
        if(m_bids[price].empty()){
            m_bids.erase(price);
        }
    }
    else{
        m_asks[price].erase(list_it);
        
        if(m_asks[price].empty()){
            m_asks.erase(price);
        }
    }
    m_orderMap.erase(orderId);
    
    #ifndef NDEBUG
        currentOrderCount--;
    #endif

    return orderId;
}

std::optional<OrderBook::OrderId> OrderBook::modifyOrder(OrderId orderId, Price newPrice, Volume newVolume){
    auto it = m_orderMap.find(orderId);
    if(it == m_orderMap.end()){
        return std::nullopt; 
    }
    
    auto list_it = it->second;
    Price oldPrice = list_it->price;
    if(oldPrice != newPrice || newVolume > list_it->quantity){
        Order modifiedOrder = *list_it;
        modifiedOrder.price = newPrice;
        modifiedOrder.quantity = newVolume;
        
        #ifndef NDEBUG
            totalOrdersAdded--;
        #endif
        
        deleteOrder(orderId);
        addOrder(modifiedOrder);
    }
    else{
        list_it->quantity = newVolume;
    }
    return orderId;
}