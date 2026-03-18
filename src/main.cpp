#include "orderBook.hpp"
#include <iostream>
#include <string>
#include <limits>

void printSeparator() {
    std::cout << "\n========================================\n";
}

void printMenu() {
    std::cout << "\n--- Order Book Menu ---\n";
    std::cout << "1. Add Order\n";
    std::cout << "2. Delete Order\n";
    std::cout << "3. Modify Order\n";
    std::cout << "4. Print Order Book\n";
    std::cout << "5. Run Demo (preset orders)\n";
    std::cout << "0. Exit\n";
    std::cout << "Enter choice: ";
}

// Helper to safely read a uint64_t
uint64_t readUint64(const std::string& prompt) {
    uint64_t value;
    std::cout << prompt;
    while (!(std::cin >> value)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid input. " << prompt;
    }
    return value;
}

// Helper to safely read a uint32_t
uint32_t readUint32(const std::string& prompt) {
    uint32_t value;
    std::cout << prompt;
    while (!(std::cin >> value)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid input. " << prompt;
    }
    return value;
}

// Helper to read order side
OrderSide readSide() {
    int choice;
    std::cout << "Side (0 = BUY, 1 = SELL): ";
    while (!(std::cin >> choice) || (choice != 0 && choice != 1)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid. Side (0 = BUY, 1 = SELL): ";
    }
    return static_cast<OrderSide>(choice);
}

void handleAddOrder(OrderBook& book) {
    printSeparator();
    std::cout << "--- Add New Order ---\n";

    uint64_t id        = readUint64("Order ID: ");
    uint64_t timestamp = readUint64("Timestamp: ");
    uint32_t price     = readUint32("Price: ");
    uint32_t quantity  = readUint32("quantity: ");
    OrderSide side     = readSide();

    Order order = {id, timestamp, price, quantity, side, OrderType::LIMIT};
    book.addOrder(order);

    std::cout << "\n>> Order " << id << " added successfully.\n";
}

void handleDeleteOrder(OrderBook& book) {
    printSeparator();
    std::cout << "--- Delete Order ---\n";

    uint64_t id = readUint64("Order ID to delete: ");
    auto result = book.deleteOrder(id);

    if (result.has_value()) {
        std::cout << "\n>> Order " << result.value() << " deleted successfully.\n";
    } else {
        std::cout << "\n>> Order " << id << " not found.\n";
    }
}

void handleModifyOrder(OrderBook& book) {
    printSeparator();
    std::cout << "--- Modify Order ---\n";

    uint64_t id       = readUint64("Order ID to modify: ");
    uint32_t newPrice = readUint32("New Price: ");
    uint32_t newquantity   = readUint32("New quantity: ");

    auto result = book.modifyOrder(id, newPrice, newquantity);

    if (result.has_value()) {
        std::cout << "\n>> Order " << result.value() << " modified successfully.\n";
    } else {
        std::cout << "\n>> Order " << id << " not found.\n";
    }
}

void runDemo(OrderBook& book) {
    printSeparator();
    std::cout << "--- Running Demo ---\n\n";

    // ---- Phase 1: Build initial order book ----
    std::cout << "[Phase 1] Adding initial orders...\n";

    Order orders[] = {
        {1, 1000000001, 100, 10, OrderSide::BUY,  OrderType::LIMIT},  // Buy  10 @ 100
        {2, 1000000002, 99,  15, OrderSide::BUY,  OrderType::LIMIT},  // Buy  15 @ 99
        {3, 1000000003, 98,  20, OrderSide::BUY,  OrderType::LIMIT},  // Buy  20 @ 98
        {4, 1000000004, 102, 12, OrderSide::SELL, OrderType::LIMIT},  // Sell 12 @ 102
        {5, 1000000005, 103, 8,  OrderSide::SELL, OrderType::LIMIT},  // Sell  8 @ 103
        {6, 1000000006, 105, 25, OrderSide::SELL, OrderType::LIMIT},  // Sell 25 @ 105
    };

    for (auto& o : orders) {
        book.addOrder(o);
        std::cout << "  Added Order " << o.id
                  << (o.side == OrderSide::BUY ? " BUY" : " SELL")
                  << "  quantity=" << o.quantity << " @ " << o.price << "\n";
    }

    std::cout << "\nOrder Book after Phase 1:\n";
    book.printBook();

    // ---- Phase 2: Matching trade ----
    printSeparator();
    std::cout << "[Phase 2] Incoming aggressive buy order that crosses the spread...\n";
    Order aggressiveBuy = {7, 1000000007, 102, 5, OrderSide::BUY, OrderType::LIMIT};
    std::cout << "  Adding BUY quantity=5 @ 102 (matches best ask)\n";
    book.addOrder(aggressiveBuy);

    std::cout << "\nOrder Book after matching:\n";
    book.printBook();

    // ---- Phase 3: Delete an order ----
    printSeparator();
    std::cout << "[Phase 3] Cancelling order ID 2 (BUY 15 @ 99)...\n";
    auto delResult = book.deleteOrder(2);
    if (delResult.has_value()) {
        std::cout << "  >> Order " << delResult.value() << " cancelled.\n";
    }

    std::cout << "\nOrder Book after cancellation:\n";
    book.printBook();

    // ---- Phase 4: Add more depth ----
    printSeparator();
    std::cout << "[Phase 4] Adding more depth to the book...\n";
    Order moreBuys[] = {
        {8,  1000000008, 100, 5,  OrderSide::BUY, OrderType::LIMIT},  // Another bid at 100
        {9,  1000000009, 101, 12, OrderSide::BUY, OrderType::LIMIT},  // New best bid
    };
    Order moreSells[] = {
        {10, 1000000010, 104, 10, OrderSide::SELL, OrderType::LIMIT},
    };

    for (auto& o : moreBuys)  { book.addOrder(o); }
    for (auto& o : moreSells) { book.addOrder(o); }

    std::cout << "\nFinal Order Book:\n";
    book.printBook();

    printSeparator();
    std::cout << "Demo complete!\n";
}

int main() {
    std::cout << "========================================\n";
    std::cout << "       Order Matching Engine v1.0       \n";
    std::cout << "========================================\n";

    OrderBook book;
    int choice = -1;

    while (true) {
        printMenu();

        if (!(std::cin >> choice)) {
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            std::cout << "Invalid input, try again.\n";
            continue;
        }

        switch (choice) {
            case 1: handleAddOrder(book);    break;
            case 2: handleDeleteOrder(book); break;
            case 3: handleModifyOrder(book); break;
            case 4:
                printSeparator();
                book.printBook();
                break;
            case 5: runDemo(book);           break;
            case 0:
                std::cout << "\nExiting. Goodbye!\n";
                return 0;
            default:
                std::cout << "Unknown option. Try again.\n";
        }
    }

    return 0;
}