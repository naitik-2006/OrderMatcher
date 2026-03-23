#pragma once

// Standard Libraries
#include <cstdint> // For strict width integer types
#include "types.hpp"

// Enums backed by 1-byte integers
enum class OrderSide : uint8_t { 
    // using uint8_t compared to bool (both consume 1byte but uint8_t support future expansion)
    BUY = 0,
    SELL = 1
};

enum class OrderType : uint8_t {
    LIMIT = 0,
    MARKET = 1 // We will only use LIMIT for V1, but good to have
};

struct IntrusiveHook {
    // Dual purpose links:
    // When FREE -> 'next' is the free list link
    // When LIVE -> 'next'/'prev' are the PriceLevel queue links
    uint32_t next{INVALID_INDEX};
    uint32_t prev{INVALID_INDEX};
};

struct Order : IntrusiveHook {
    // 8-byte variables first
    OrderId id;                   // Id can we very large, so we use uint64_t

    // We will move it into seperate cold struct, managed by engine only
    // Timestamp timestamp;            // Timestamp in nanoseconds can we very large
    
    // 4-byte variables next
    Price price;                // For decimals, we multiply by fixed point to convert in integer
    Volume quantity;     
    
    // 1-byte variables last
    OrderSide side;                 // Buy or Sell , Using uint8_t to save space
    OrderType type;                 // Limit or Market , Using uint8_t to save space

    Order(OrderId _id, Price _price, Volume _qty, OrderSide _side, OrderType _type) :
        id(_id),
        price(_price),
        quantity(_qty),
        side(_side),
        type(_type){

        }

    Order() = default;
};

using OrderNode = Order;