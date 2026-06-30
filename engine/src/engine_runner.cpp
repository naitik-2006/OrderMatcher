#include "engine_runner.hpp"

void EngineRunner::run() {
    m_running.store(true, std::memory_order_release);

    // Thread 1: Gateway — TCP accept + recv loop
    m_gw_thread = std::thread([this]() {
        std::cout << "[Engine] Gateway thread started\n";
        m_order_gw.run();
        std::cout << "[Engine] Gateway thread stopped\n";
    });

    // Thread 2: Market Data I/O — drains the MarketGateway's internal SPSC
    m_md_io_thread = std::thread([this]() {
        std::cout << "[Engine] Market data I/O thread started\n";
        m_market_gw.runIO();
        std::cout << "[Engine] Market data I/O thread stopped\n";
    });

    // Thread 3 (this thread): Engine — single-threaded matching core.
    std::cout << "[Engine] Engine thread running (main thread)\n";
    EngineCmd cmd;
    while (m_running.load(std::memory_order_acquire)) {
        if (m_queue->pop(cmd)) {
            switch (cmd.type) {
                case EngineCmdType::ADD:
                    m_book.addOrder(cmd.order);
                    break;
                case EngineCmdType::CANCEL:
                    (void)m_book.deleteOrder(cmd.order.id);
                    break;
                case EngineCmdType::MODIFY:
                    (void)m_book.modifyOrder(cmd.order.id, cmd.order.price, cmd.order.quantity);
                    break;
            }
        } else {
            SPSC_PAUSE();
        }
    }

    // Clean up
    m_order_gw.stop();
    m_market_gw.stop();

    if (m_gw_thread.joinable())     m_gw_thread.join();
    if (m_md_io_thread.joinable())  m_md_io_thread.join();

    std::cout << "[Engine] All threads stopped\n";
}

void EngineRunner::stop() noexcept {
    m_running.store(false, std::memory_order_release);
    m_order_gw.stop();
    m_market_gw.stop();
}
