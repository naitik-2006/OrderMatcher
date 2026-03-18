#pragma once

// Standard Libraries
#include <cstdint> // For strict width integer types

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

struct Order {
    // 8-byte variables first
    uint64_t id;                   // Id can we very large, so we use uint64_t
    uint64_t timestamp;            // Timestamp in nanoseconds can we very large
    
    // 4-byte variables next
    uint32_t price;                // For decimals, we multiply by fixed point to convert in integer
    uint32_t quantity;           
    
    // 1-byte variables last
    OrderSide side;                 // Buy or Sell , Using uint8_t to save space
    OrderType type;                 // Limit or Market , Using uint8_t to save space
};