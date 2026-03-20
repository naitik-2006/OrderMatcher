#include <iostream>
#include "orderBook.hpp"

void OrderBook::printBook() const {
    std::cout << "Order Book:" << std::endl;
    std::cout << "Bids (Buy Orders):" << std::endl;
    for (const auto& [price, orders] : m_bids) {
        std::cout << "Price: " << price << " -> ";
        for (const auto& order : orders) {
            std::cout << "ID: " << order.id << ", quantity: " << order.quantity << "; ";
        }
        std::cout << std::endl;
    }
    std::cout << "Asks (Sell Orders):" << std::endl;
    for (const auto& [price, orders] : m_asks) {
        std::cout << "Price: " << price << " -> ";
        for (const auto& order : orders) {
            std::cout << "ID: " << order.id << ", quantity: " << order.quantity << "; ";
        }
        std::cout << std::endl;
    }
}