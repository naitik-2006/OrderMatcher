#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <thread>

#ifdef _WIN32
    #include <winsock2.h>
    typedef int socklen_t;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR -1
    typedef int SOCKET;
#endif

#include "order.hpp"
#include "trade.hpp"
#include "spsc_queue.hpp"
#include "wire_protocol.hpp"
#include <memory>

struct Session {
    int      socket_fd;     // TCP socket file descriptor (POSIX) or SOCKET (Win)
    uint64_t client_id;     // authenticated client identifier
    uint32_t order_rate;    // orders submitted this second (for rate limiting)
    uint32_t rate_limit;    // max orders/sec for this session
};

class OrderGateway {
public:
    OrderGateway(const std::string& host, uint16_t port, std::shared_ptr<OrderQueue> queue);
    ~OrderGateway();

    // Non-copyable / non-movable (owns socket + thread resources)
    OrderGateway(const OrderGateway&)            = delete;
    OrderGateway& operator=(const OrderGateway&) = delete;

    void run();

#ifdef __linux__
    /**
     * @brief High-performance epoll-based run loop for Linux.
     */
    void run_epoll();
#endif

    void stop() noexcept;
    void onTrade(const Trade& t) noexcept;

private:
    int _acceptSession();

    bool _handleSession(Session& session);

    void _handleNewOrder(Session& session, const WireNewOrder& wire);

    void _handleCancelOrder(Session& session, const WireCancelOrder& wire);

    void _handleModifyOrder(Session& session, const WireModifyOrder& wire);

    void _sendExecReport(int socket_fd, const WireExecReport& report) noexcept;

    void _registerOrder(uint64_t order_id, int socket_fd);

    void _unregisterOrder(uint64_t order_id) noexcept;

    // ── State ──────────────────────────────────────────────────────────────
    std::string  m_host;
    uint16_t     m_port;
    std::shared_ptr<OrderQueue> m_queue;
    std::atomic<bool> m_running{false};

    SOCKET m_listen_sock{INVALID_SOCKET};

    std::unordered_map<uint64_t, int > m_order_to_socket;
    std::mutex m_socket_mutex;
};
