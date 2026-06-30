#pragma once
/**
 * @file trade.hpp
 * @brief Trade event and TradeListener interface
 *
 * The engine fires a Trade on every partial or full fill.
 * Components that care about fills register as a TradeListener:
 *
 *   - MarketGateway : broadcasts the fill via UDP multicast to the world
 *   - OrderGateway  : sends an execution report back to the originating client
 *                     (maps taker_id/maker_id → TCP connection)
 *   - Logger        : append to audit trail
 *   - RiskEngine    : update P&L, position limits
 */

#include "types.hpp"
#include <cstdint>

struct Trade {
    uint64_t  trade_id;    
    OrderId   taker_id;    
    OrderId   maker_id;  
    Price     price;      
    Volume    quantity;   
    Timestamp timestamp;   
};

class TradeListener {
public:
    virtual void onTrade(const Trade& t) noexcept = 0;
    virtual ~TradeListener() = default;
};
