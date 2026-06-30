#pragma once

/**
 *  Source 1 — Trade prints (via TradeListener):
 *  Source 2 — BBO (Best Bid / Offer) updates:
 *  - Subscribers detect gaps via sequence numbers and request retransmission
 *    from a separate TCP "gap-fill" server (not implemented here).
 */

#include <cstdint>
#include <string>
#include <atomic>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #define INVALID_SOCKET (-1)
    typedef int SOCKET;
#endif

#include "trade.hpp"
#include "types.hpp"
#include "wire_protocol.hpp"

struct MarketDataPacket {
    enum class Kind : uint8_t { TRADE, BBO } kind;
    union {
        WireTrade     trade;
        WireBBOUpdate bbo;
    };
};

#include "spsc_queue.hpp"
using MarketDataQueue = SPSCQueue<MarketDataPacket, 4096>;

class MarketGateway {
public:
    /**
     * @param multicast_group  Multicast IP, e.g. "239.0.0.1"
     * @param port             UDP port subscribers listen on, e.g. 9002
     */
    MarketGateway(const std::string& multicast_group, uint16_t port);
    ~MarketGateway();

    // Non-copyable / non-movable
    MarketGateway(const MarketGateway&)            = delete;
    MarketGateway& operator=(const MarketGateway&) = delete;

    void onTrade(const Trade& t) noexcept;

    void publishBBO(Price bid_price, Volume bid_qty,
                    Price ask_price, Volume ask_qty) noexcept;

    void runIO();

    void stop() noexcept;

private:
    void _sendPacket(const MarketDataPacket& pkt) noexcept;

    std::string  m_multicast_group;
    uint16_t     m_port;
    std::atomic<bool>     m_running{false};
    std::atomic<uint64_t> m_seq_num{1};  // shared sequence counter for all MD msgs

    MarketDataQueue m_send_queue;        // engine → I/O thread handoff

    SOCKET      m_sock{INVALID_SOCKET};
    sockaddr_in m_dest_addr{};
};
