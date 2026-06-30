#pragma once

#include "order.hpp"
#include "trade.hpp"
#include "spsc_queue.hpp"
#include "order_gateway.hpp"
#include "market_gateway.hpp"
#include "orderBook.hpp"

#include <thread>
#include <atomic>
#include <iostream>
#include <csignal>

struct GatewayDispatcher {
    OrderGateway&  order_gw;
    MarketGateway& market_gw;

    // Called on ENGINE THREAD — must be non-blocking.
    inline void onTrade(const Trade& t) noexcept {
        order_gw.onTrade(t);   
        market_gw.onTrade(t); 
    }
};

class EngineRunner {
public:
    EngineRunner(const std::string& tcp_host, uint16_t tcp_port,
                 const std::string& mcast_group, uint16_t mcast_port)
        : m_queue{std::make_shared<OrderQueue>()}
        , m_order_gw{tcp_host, tcp_port, m_queue}
        , m_market_gw{mcast_group, mcast_port}
        , m_dispatcher{m_order_gw, m_market_gw}
        , m_dispatcher_as_listener(m_dispatcher)
        , m_book(&m_dispatcher_as_listener)   // see note below
    {
    }

    // Run all threads. Blocks until stop() is called.
    void run();

    // Signal all threads to stop cleanly.
    void stop() noexcept;

    ~EngineRunner() {
        stop();
    }

private:
    std::shared_ptr<OrderQueue> m_queue;
    OrderGateway    m_order_gw;
    MarketGateway   m_market_gw;
    GatewayDispatcher m_dispatcher;

    struct DispatcherAdapter : public TradeListener {
        GatewayDispatcher& d;
        explicit DispatcherAdapter(GatewayDispatcher& d) : d(d) {}
        void onTrade(const Trade& t) noexcept override { d.onTrade(t); }
    };

    DispatcherAdapter m_dispatcher_as_listener{m_dispatcher};
    OrderBook         m_book;

    std::atomic<bool> m_running{false};

    std::thread m_gw_thread;
    std::thread m_engine_thread;
    std::thread m_md_io_thread;
};
