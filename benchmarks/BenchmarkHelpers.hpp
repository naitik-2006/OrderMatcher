#pragma once
#include <vector>
#include <random>
#include <chrono>
#include "order.hpp"

inline std::mt19937_64 & getRng() {
    static std::mt19937_64 gen(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::high_resolution_clock::now().time_since_epoch()
        ).count()
    );
    return gen;
}

inline uint32_t randomVolume(uint32_t L, uint32_t R) {
    std::uniform_int_distribution<uint32_t> dis(L, R);
    return dis(getRng());
}

inline uint32_t randomPrice(uint32_t L, uint32_t R) {
    std::uniform_int_distribution<uint32_t> dis(L, R);
    return dis(getRng());
}

inline Order makeOrder(uint64_t id, OrderSide side, uint32_t price, uint32_t qty) {
    Order o;
    o.id        = id;
    o.timestamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    o.price     = price;
    o.quantity  = qty;
    o.side      = side;
    o.type      = OrderType::LIMIT;
    return o;
}

// Generate N orders around a mid price
inline std::vector<Order> generateOrders(int count, uint32_t midPrice = 1000) {
    std::vector<Order> orders;
    orders.reserve(count);
    for (int i = 0; i < count; i++) {
        OrderSide side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
        uint32_t  price = randomPrice(midPrice - 1000, midPrice + 1000);
        uint32_t  qty   = randomVolume(1, 5000);
        orders.push_back(makeOrder(i + 1, side, price, qty));
    }
    return orders;
}