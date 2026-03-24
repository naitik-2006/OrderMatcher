#include <iostream>
#include "orderBook.hpp"

void OrderBook::printBook() const {
    std::cout << "\nOrder Book State:\n";

    std::cout << "  --- ASKS ---\n";
    for (auto it = m_asks.begin(); it != m_asks.end(); ++it) {
        std::cout << "    Price: " << it.price() << " -> ";
        OrderIdx curr = it.level().head();
        while (curr != INVALID_INDEX) {
            const auto& node = m_orderPool[curr];
            std::cout << "[ID: " << node.id << ", Qty: " << node.quantity << "] ";
            curr = node.next;
        }
        std::cout << '\n';
    }

    std::cout << "  --- BIDS ---\n";
    for (auto it = m_bids.begin(); it != m_bids.end(); ++it) {
        std::cout << "    Price: " << it.price() << " -> ";
        OrderIdx curr = it.level().head();
        while (curr != INVALID_INDEX) {
            const auto& node = m_orderPool[curr];
            std::cout << "[ID: " << node.id << ", Qty: " << node.quantity << "] ";
            curr = node.next;
        }
        std::cout << '\n';
    }
    std::cout << "------------------\n";
}