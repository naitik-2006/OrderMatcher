#include "order_gateway.hpp"
#include <iostream>
#include <cstring>
#include <thread>

#ifdef _WIN32
    #include <ws2tcpip.h>  // inet_pton
    #include <mstcpip.h>   // TCP_NODELAY on Windows
#endif

#ifdef __linux__
    #include <sys/epoll.h>
    #include <fcntl.h>
    #include <netinet/tcp.h>  // TCP_NODELAY
#endif


OrderGateway::OrderGateway(const std::string& host, uint16_t port, std::shared_ptr<OrderQueue> queue)
    : m_host(host), m_port(port), m_queue(std::move(queue))
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
    }
#endif

    m_listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_listen_sock == INVALID_SOCKET) {
        std::cerr << "Failed to create TCP socket\n";
    }

    int opt = 1;
    setsockopt(m_listen_sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(m_port);
    inet_pton(AF_INET, m_host.c_str(), &addr.sin_addr);


    if (bind(m_listen_sock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "Failed to bind TCP socket\n";
    }
    
    if (listen(m_listen_sock, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "Failed to listen on TCP socket\n";
    }

    std::cout << "[OrderGateway] Listening on TCP "
              << m_host << ":" << m_port << "\n";
}

OrderGateway::~OrderGateway() {
    stop();
#ifdef _WIN32
    if (m_listen_sock != INVALID_SOCKET) {
        closesocket(m_listen_sock);
    }
    WSACleanup();
#else
    if (m_listen_sock != INVALID_SOCKET) {
        close(m_listen_sock);
    }
#endif
}

void OrderGateway::run() {
    m_running.store(true, std::memory_order_release);
    std::cout << "[OrderGateway] Starting thread-per-connection accept loop\n";

    while (m_running.load(std::memory_order_acquire)) {
        int client_fd = _acceptSession();
        if (client_fd < 0) continue;
        
        std::thread([this, client_fd]() {
            Session s{client_fd, 0, 0, 1000};
            while (m_running.load(std::memory_order_acquire) && _handleSession(s)) {}
            
#ifdef _WIN32
            closesocket(client_fd);
#else
            close(client_fd);
#endif
        }).detach();
    }
}

#ifdef __linux__
void OrderGateway::run_epoll() {
    m_running.store(true, std::memory_order_release);
    std::cout << "[OrderGateway] Starting epoll accept loop\n";

    int epoll_fd = epoll_create1(0);
    if (epoll_fd < 0) return;

    epoll_event ev, events[64];
    ev.events = EPOLLIN;
    ev.data.fd = m_listen_sock;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, m_listen_sock, &ev) < 0) {
        close(epoll_fd);
        return;
    }

    while (m_running.load(std::memory_order_acquire)) {
        int nfds = epoll_wait(epoll_fd, events, 64, 100);
        if (nfds < 0) break;

        for (int i = 0; i < nfds; ++i) {
            if (events[i].data.fd == m_listen_sock) {
                // New connection
                int client_fd = _acceptSession();
                if (client_fd >= 0) {
                    // Set non-blocking
                    int flags = fcntl(client_fd, F_GETFL, 0);
                    fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);
                    
                    ev.events = EPOLLIN | EPOLLET; // Edge triggered
                    ev.data.fd = client_fd;
                    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &ev);
                }
            } else {
                // Data on existing connection
                int client_fd = events[i].data.fd;
                Session s{client_fd, 0, 0, 1000};
                if (!_handleSession(s)) {
                    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, nullptr);
                    close(client_fd);
                }
            }
        }
    }
    close(epoll_fd);
}
#endif

void OrderGateway::stop() noexcept {
    m_running.store(false, std::memory_order_release);
#ifdef _WIN32
    if (m_listen_sock != INVALID_SOCKET) {
        closesocket(m_listen_sock);
        m_listen_sock = INVALID_SOCKET;
    }
#else
    if (m_listen_sock != INVALID_SOCKET) {
        shutdown(m_listen_sock, SHUT_RDWR);
        close(m_listen_sock);
        m_listen_sock = INVALID_SOCKET;
    }
#endif
}

// ── TradeListener ─────────────────────────────────────────────────────────────
void OrderGateway::onTrade(const Trade& t) noexcept {
    std::lock_guard<std::mutex> lock(m_socket_mutex);

    auto taker_it = m_order_to_socket.find(t.taker_id);
    if (taker_it != m_order_to_socket.end()) {
        WireExecReport report{};
        report.msg_type   = MsgType::EXEC_FILL;  // simplification: always FILL
        report.fill_price = t.price;
        report.fill_qty   = t.quantity;
        report.order_id   = t.taker_id;
        report.trade_id   = t.trade_id;
        _sendExecReport(taker_it->second, report);
    }

    // Notify the maker (passive/resting order)
    auto maker_it = m_order_to_socket.find(t.maker_id);
    if (maker_it != m_order_to_socket.end()) {
        WireExecReport report{};
        report.msg_type   = MsgType::EXEC_PARTIAL; // maker may still have qty
        report.fill_price = t.price;
        report.fill_qty   = t.quantity;
        report.order_id   = t.maker_id;
        report.trade_id   = t.trade_id;
        _sendExecReport(maker_it->second, report);
    }
}


int OrderGateway::_acceptSession() {
    sockaddr_in client_addr{};
    socklen_t addr_len = sizeof(client_addr);
    SOCKET client_fd = accept(m_listen_sock, (sockaddr*)&client_addr, &addr_len);
    if (client_fd == INVALID_SOCKET) return -1;

    // Disable Nagle's algorithm so that small exec-report packets (32 bytes)
    // are sent immediately without waiting for the 200 ms Nagle batching timer.
    int flag = 1;
    setsockopt(static_cast<int>(client_fd), IPPROTO_TCP, TCP_NODELAY,
               reinterpret_cast<const char*>(&flag), sizeof(flag));

    return static_cast<int>(client_fd);
}

bool OrderGateway::_handleSession(Session& session) {
    uint8_t msg_type;
    if (recv(session.socket_fd, reinterpret_cast<char*>(&msg_type), 1, 0) <= 0)
        return false;

    switch (msg_type) {
        case MsgType::NEW_ORDER: {
            WireNewOrder wire{};
            wire.msg_type = msg_type;
            const int remaining = static_cast<int>(sizeof(wire) - 1);
            if (recv(session.socket_fd, reinterpret_cast<char*>(&wire) + 1,
                     remaining, MSG_WAITALL) != remaining) return false;
            _handleNewOrder(session, wire);
            break;
        }
        case MsgType::CANCEL_ORDER: {
            WireCancelOrder wire{};
            wire.msg_type = msg_type;
            const int remaining = static_cast<int>(sizeof(wire) - 1);
            if (recv(session.socket_fd, reinterpret_cast<char*>(&wire) + 1,
                     remaining, MSG_WAITALL) != remaining) return false;
            _handleCancelOrder(session, wire);
            break;
        }
        case MsgType::MODIFY_ORDER: {
            WireModifyOrder wire{};
            wire.msg_type = msg_type;
            const int remaining = static_cast<int>(sizeof(wire) - 1);
            if (recv(session.socket_fd, reinterpret_cast<char*>(&wire) + 1,
                     remaining, MSG_WAITALL) != remaining) return false;
            _handleModifyOrder(session, wire);
            break;
        }
        default:
            return false;
    }
    return true;
}

void OrderGateway::_handleNewOrder(Session& session, const WireNewOrder& wire) {
    // Validate
    if (wire.quantity == 0 || wire.price == 0) {
        WireExecReport rej{};
        rej.msg_type  = MsgType::EXEC_REJECT;
        rej.order_id  = wire.order_id;
        _sendExecReport(session.socket_fd, rej);
        return;
    }

    // Register routing before pushing (engine may fire onTrade very quickly)
    _registerOrder(wire.order_id, session.socket_fd);

    // Build internal EngineCmd and push to engine SPSC queue
    EngineCmd cmd;
    cmd.type       = EngineCmdType::ADD;
    cmd.order.id       = wire.order_id;
    cmd.order.price    = wire.price;
    cmd.order.quantity = wire.quantity;
    cmd.order.side     = static_cast<OrderSide>(wire.side);
    cmd.order.type     = OrderType::LIMIT;

    while (!m_queue->push(cmd)) {
        SPSC_PAUSE(); // back-pressure: yield pipeline while queue drains
    }
}

void OrderGateway::_handleCancelOrder(Session& session, const WireCancelOrder& wire) {
    EngineCmd cmd;
    cmd.type = EngineCmdType::CANCEL;
    cmd.order.id = wire.order_id;

    while (!m_queue->push(cmd)) {
        SPSC_PAUSE();
    }
    (void)session;
}

void OrderGateway::_handleModifyOrder(Session& session, const WireModifyOrder& wire) {
    EngineCmd cmd;
    cmd.type = EngineCmdType::MODIFY;
    cmd.order.id = wire.order_id;
    cmd.order.price = wire.new_price;
    cmd.order.quantity = wire.new_quantity;

    while (!m_queue->push(cmd)) {
        SPSC_PAUSE();
    }
    (void)session;
}

void OrderGateway::_sendExecReport(int socket_fd, const WireExecReport& report) noexcept {
    send(socket_fd, (const char*)&report, sizeof(report), 0);
}

void OrderGateway::_registerOrder(uint64_t order_id, int socket_fd) {
    std::lock_guard<std::mutex> lock(m_socket_mutex);
    m_order_to_socket[order_id] = socket_fd;
}

void OrderGateway::_unregisterOrder(uint64_t order_id) noexcept {
    std::lock_guard<std::mutex> lock(m_socket_mutex);
    m_order_to_socket.erase(order_id);
}
