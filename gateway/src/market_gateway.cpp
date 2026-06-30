#include "market_gateway.hpp"
#include <cstring>
#include <iostream>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
#endif

MarketGateway::MarketGateway(const std::string& multicast_group, uint16_t port)
    : m_multicast_group(multicast_group), m_port(port)
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
    }
#endif

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock < 0) {
        std::cerr << "Failed to create UDP socket\n";
    }

    int ttl = 1;
    setsockopt(m_sock, IPPROTO_IP, IP_MULTICAST_TTL, (const char*)&ttl, sizeof(ttl));

    memset(&m_dest_addr, 0, sizeof(m_dest_addr));
    m_dest_addr.sin_family = AF_INET;
    m_dest_addr.sin_port = htons(m_port);
    inet_pton(AF_INET, m_multicast_group.c_str(), &m_dest_addr.sin_addr);

    std::cout << "[MarketGateway] Ready to multicast on UDP "
              << m_multicast_group << ":" << m_port << "\n";
}

MarketGateway::~MarketGateway() {
    stop();
#ifdef _WIN32
    closesocket(m_sock);
    WSACleanup();
#else
    close(m_sock);
#endif
}

void MarketGateway::onTrade(const Trade& t) noexcept {
    MarketDataPacket pkt;
    pkt.kind = MarketDataPacket::Kind::TRADE;

    WireTrade& wire       = pkt.trade;
    wire.seq_num          = m_seq_num.fetch_add(1, std::memory_order_relaxed);
    wire.msg_type         = MsgType::MD_TRADE;
    std::memset(wire._pad, 0, sizeof(wire._pad));
    wire.price            = t.price;
    wire.quantity         = t.quantity;
    wire.taker_id         = t.taker_id;
    wire.maker_id         = t.maker_id;
    wire.trade_id         = t.trade_id;

    if (!m_send_queue.push(pkt)) {}
}

void MarketGateway::publishBBO(Price bid_price, Volume bid_qty,
                                Price ask_price, Volume ask_qty) noexcept {
    MarketDataPacket pkt;
    pkt.kind = MarketDataPacket::Kind::BBO;

    WireBBOUpdate& wire    = pkt.bbo;
    wire.seq_num           = m_seq_num.fetch_add(1, std::memory_order_relaxed);
    wire.msg_type          = MsgType::MD_BBO_UPDATE;
    std::memset(wire._pad, 0, sizeof(wire._pad));
    wire.best_bid_price    = bid_price;
    wire.best_bid_qty      = bid_qty;
    wire.best_ask_price    = ask_price;
    wire.best_ask_qty      = ask_qty;

    if (!m_send_queue.push(pkt)) {
        // TODO: increment a drop counter / metric
    }
}

void MarketGateway::runIO() {
    m_running.store(true, std::memory_order_release);
    MarketDataPacket pkt;

    while (m_running.load(std::memory_order_acquire)) {
        if (m_send_queue.pop(pkt)) {
            _sendPacket(pkt);
        }
    }
}

void MarketGateway::stop() noexcept {
    m_running.store(false, std::memory_order_release);
}

// ── Internal send ─────────────────────────────────────────────────────────────
void MarketGateway::_sendPacket(const MarketDataPacket& pkt) noexcept {
    switch (pkt.kind) {
        case MarketDataPacket::Kind::TRADE:
            sendto(m_sock, (const char*)&pkt.trade, sizeof(WireTrade), 0,
                   (sockaddr*)&m_dest_addr, sizeof(m_dest_addr));
            break;
        case MarketDataPacket::Kind::BBO:
            sendto(m_sock, (const char*)&pkt.bbo, sizeof(WireBBOUpdate), 0,
                   (sockaddr*)&m_dest_addr, sizeof(m_dest_addr));
            break;
    }
}
