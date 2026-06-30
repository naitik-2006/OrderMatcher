#include "engine_runner.hpp"
#include <iostream>
#include <csignal>
#include <cstdlib>

// Global runner so the signal handler can reach it
static EngineRunner* g_runner = nullptr;

static void handleSignal(int sig) {
    std::cout << "\n[engine_main] Signal " << sig << " received. Stopping...\n";
    if (g_runner) g_runner->stop();
}

int main(int argc, char* argv[]) {
    const std::string tcp_host  = "0.0.0.0";
    const uint16_t    tcp_port  = (argc > 1) ? static_cast<uint16_t>(std::atoi(argv[1])) : 9001;
    const std::string mcast_ip  = (argc > 2) ? argv[2] : "239.0.0.1";
    const uint16_t    mcast_port = (argc > 3) ? static_cast<uint16_t>(std::atoi(argv[3])) : 9002;

    std::cout << "=== Exchange Engine ===\n";
    std::cout << "  Order Gateway : TCP  " << tcp_host << ":" << tcp_port << "\n";
    std::cout << "  Market Data   : UDP  " << mcast_ip << ":" << mcast_port << "\n\n";

    std::signal(SIGINT,  handleSignal);
    std::signal(SIGTERM, handleSignal);

    EngineRunner runner(tcp_host, tcp_port, mcast_ip, mcast_port);
    g_runner = &runner;
    runner.run();

    std::cout << "[engine_main] Exited cleanly.\n";
    return 0;
}
