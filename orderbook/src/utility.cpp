#include <iostream>
#include "orderBook.hpp"

void OrderBook::printBook() const {
    std::cout << "\nOrder Book State:" << std::endl;
    
    std::cout << "  --- ASKS ---" << std::endl;
    for (const auto& [price, price_level] : m_asks) {
        std::cout << "    Price: " << price << " -> ";
        OrderIdx curr = price_level.head();
        while(curr != INVALID_INDEX){
            const auto& node = m_orderPool[curr];
            std::cout << "[ID: " << node.id << ", Qty: " << node.quantity << "] ";
            curr = node.next;
        }
        std::cout << std::endl;
    }

    std::cout << "  --- BIDS ---" << std::endl;
    for (const auto& [price, price_level] : m_bids) {
        std::cout << "    Price: " << price << " -> ";
        OrderIdx curr = price_level.head();
        while(curr != INVALID_INDEX){
            const auto& node = m_orderPool[curr];
            std::cout << "[ID: " << node.id << ", Qty: " << node.quantity << "] ";
            curr = node.next;
        }
        std::cout << std::endl;
    }
    std::cout << "------------------" << std::endl;
}