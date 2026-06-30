#pragma once

#include <cstdint>
#include <cstddef>

// These values are suggested by the AI (said it is debugging firendly)
// Basically the idea is grouping the things

namespace MsgType {
    // Inbound (client → Order Gateway)
    inline constexpr uint8_t NEW_ORDER    = 0x01;
    inline constexpr uint8_t CANCEL_ORDER = 0x02;
    inline constexpr uint8_t MODIFY_ORDER = 0x03;

    // Outbound — Execution Reports (Order Gateway → client)
    inline constexpr uint8_t EXEC_ACK        = 0xA1;   // order accepted, resting
    inline constexpr uint8_t EXEC_PARTIAL    = 0xA2;   // partial fill
    inline constexpr uint8_t EXEC_FILL       = 0xA3;   // fully filled
    inline constexpr uint8_t EXEC_CANCEL_ACK = 0xA4;   // cancel confirmed
    inline constexpr uint8_t EXEC_REJECT     = 0xA5;   // rejected

    // Outbound — Market Data (Market Gateway → UDP subscribers)
    inline constexpr uint8_t MD_TRADE      = 0x01;   // trade print
    inline constexpr uint8_t MD_BBO_UPDATE = 0x02;   // best bid/offer changed
}

// INBOUND: Client → Order Gateway (TCP)

#pragma pack(push, 1)
struct WireNewOrder {
    uint8_t  msg_type;      // MsgType::NEW_ORDER
    uint8_t  side;          // 0x00 = BUY, 0x01 = SELL
    uint8_t  _pad[2];
    uint32_t price;         // fixed-point x100
    uint32_t quantity;      // lots
    uint64_t order_id;      // exchange-assigned (or client-assigned pre-trade)
    uint64_t cl_ord_id;     // client's own reference for reconciliation
};
// sizeof(WireNewOrder) == 28: 1+1+2+4+4+8+8

struct WireCancelOrder {
    uint8_t  msg_type;      // MsgType::CANCEL_ORDER
    uint8_t  _pad[7];
    uint64_t order_id;      // which order to cancel
};
// sizeof(WireCancelOrder) == 16: 1+7+8

struct WireModifyOrder {
    uint8_t  msg_type;      // MsgType::MODIFY_ORDER
    uint8_t  _pad[3];
    uint32_t new_price;
    uint32_t new_quantity;
    uint64_t order_id;
};
// sizeof(WireModifyOrder) == 20: 1+3+4+4+8

// OUTBOUND: Order Gateway → Client (TCP)
struct WireExecReport {
    uint8_t  msg_type;      // EXEC_ACK / EXEC_PARTIAL / EXEC_FILL / etc.
    uint8_t  _pad[3];
    uint32_t fill_price;    // 0 if no fill (ACK, REJECT, CANCEL_ACK)
    uint32_t fill_qty;      // quantity filled in this event
    uint32_t leaves_qty;    // quantity still open (0 = fully done)
    uint64_t order_id;
    uint64_t trade_id;      // engine-assigned; 0 for non-fill reports
};
// sizeof(WireExecReport) == 32: 1+3+4+4+4+8+8

// OUTBOUND: Market Gateway → UDP Subscribers
struct WireTrade {
    uint64_t seq_num;       // per-instrument sequence number; gaps mean packet loss
    uint8_t  msg_type;      // MsgType::MD_TRADE
    uint8_t  _pad[3];
    uint32_t price;
    uint32_t quantity;
    uint64_t taker_id;
    uint64_t maker_id;
    uint64_t trade_id;
};
// sizeof(WireTrade) == 44: 8+1+3+4+4+8+8+8

struct WireBBOUpdate {
    uint64_t seq_num;       // same sequence space as WireTrade
    uint8_t  msg_type;      // MsgType::MD_BBO_UPDATE
    uint8_t  _pad[3];
    uint32_t best_bid_price;
    uint32_t best_bid_qty;
    uint32_t best_ask_price;
    uint32_t best_ask_qty;
};
// sizeof(WireBBOUpdate) == 28: 8+1+3+4+4+4+4

#pragma pack(pop)
