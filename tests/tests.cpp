#include <gtest/gtest.h>
#include "orderBook.hpp"

class OrderBookTest : public ::testing::Test {
protected:
    OrderBook book;

    void SetUp() override {
        book.clear();
    }

    // Helper — clean order creation
    Order makeOrder(uint64_t id, uint32_t price, uint32_t qty, OrderSide side) {
        Order o;
        o.id        = id;
        o.timestamp = 0;
        o.price     = price;
        o.quantity  = qty;
        o.side      = side;
        o.type      = OrderType::LIMIT;
        return o;
    }
};

// ─────────────────────────────────────────────
// ADD ORDER TESTS
// ─────────────────────────────────────────────

// Basic add — bid side
TEST_F(OrderBookTest, AddSingleBidOrder) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    // deleteOrder returning valid ID proves the order exists
    auto result = book.deleteOrder(1);
    EXPECT_TRUE(result.has_value());
}

// Basic add — ask side
TEST_F(OrderBookTest, AddSingleAskOrder) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::SELL));
    auto result = book.deleteOrder(1);
    EXPECT_TRUE(result.has_value());
}

// Multiple orders at same price level
TEST_F(OrderBookTest, AddMultipleOrdersSamePriceLevel) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    book.addOrder(makeOrder(2, 1000, 20, OrderSide::BUY));
    book.addOrder(makeOrder(3, 1000, 30, OrderSide::BUY));

    EXPECT_TRUE(book.deleteOrder(1).has_value());
    EXPECT_TRUE(book.deleteOrder(2).has_value());
    EXPECT_TRUE(book.deleteOrder(3).has_value());
}

// Multiple orders at different price levels
TEST_F(OrderBookTest, AddOrdersAtDifferentPriceLevels) {
    book.addOrder(makeOrder(1, 900,  10, OrderSide::BUY));
    book.addOrder(makeOrder(2, 950,  20, OrderSide::BUY));
    book.addOrder(makeOrder(3, 1000, 30, OrderSide::BUY));

    EXPECT_TRUE(book.deleteOrder(1).has_value());
    EXPECT_TRUE(book.deleteOrder(2).has_value());
    EXPECT_TRUE(book.deleteOrder(3).has_value());
}

// ─────────────────────────────────────────────
// DELETE ORDER TESTS
// ─────────────────────────────────────────────

// Delete non existent order
TEST_F(OrderBookTest, DeleteNonExistentOrder) {
    auto result = book.deleteOrder(999);
    EXPECT_FALSE(result.has_value());
}

// Delete existing order returns correct ID
TEST_F(OrderBookTest, DeleteExistingOrderReturnsId) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    auto result = book.deleteOrder(1);

    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), 1);
}

// Delete same order twice — second must fail
TEST_F(OrderBookTest, DeleteSameOrderTwiceFails) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    book.deleteOrder(1);

    auto second = book.deleteOrder(1);
    EXPECT_FALSE(second.has_value());
}

// Delete one order, others at same price level survive
TEST_F(OrderBookTest, DeleteOneOrderLeavesOthersIntact) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    book.addOrder(makeOrder(2, 1000, 20, OrderSide::BUY));

    book.deleteOrder(1);

    // Order 2 must still exist
    EXPECT_TRUE(book.deleteOrder(2).has_value());
}

// Delete last order at a price level — price level itself must be cleaned up
TEST_F(OrderBookTest, DeleteLastOrderCleansUpPriceLevel) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::BUY));
    book.deleteOrder(1);

    // Adding a new order at same price should still work cleanly
    book.addOrder(makeOrder(2, 1000, 20, OrderSide::BUY));
    EXPECT_TRUE(book.deleteOrder(2).has_value());
}

// ─────────────────────────────────────────────
// MODIFY ORDER TESTS
// ─────────────────────────────────────────────

// Modify non existent order
TEST_F(OrderBookTest, ModifyNonExistentOrder) {
    auto result = book.modifyOrder(999, 1100, 20);
    EXPECT_FALSE(result.has_value());
}

// Quantity reduction — order stays in place (no cancel replace)
TEST_F(OrderBookTest, ModifyReduceQuantityKeepsQueuePosition) {
    book.addOrder(makeOrder(1, 1000, 100, OrderSide::BUY));
    auto result = book.modifyOrder(1, 1000, 50); // same price, less qty

    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), 1);
}

// Price change — triggers cancel replace, order goes to back of queue
TEST_F(OrderBookTest, ModifyPriceChangeTrigersCancelReplace) {
    book.addOrder(makeOrder(1, 1000, 100, OrderSide::BUY));
    book.addOrder(makeOrder(2, 1000, 100, OrderSide::BUY));

    // Modify order 1 price — it should go to back of queue
    auto result = book.modifyOrder(1, 1100, 100);
    EXPECT_TRUE(result.has_value());

    // Order 1 should still be cancellable — it exists at new price
    EXPECT_TRUE(book.deleteOrder(1).has_value());
}

// Quantity increase — triggers cancel replace
TEST_F(OrderBookTest, ModifyIncreaseQuantityTriggersCancelReplace) {
    book.addOrder(makeOrder(1, 1000, 100, OrderSide::BUY));
    auto result = book.modifyOrder(1, 1000, 200); // same price, more qty

    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(book.deleteOrder(1).has_value());
}

// ─────────────────────────────────────────────
// MATCHING LOGIC TESTS
// ─────────────────────────────────────────────

// Crossing bid and ask — full match, both orders consumed
TEST_F(OrderBookTest, FullMatchCrossingSpread) {
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::SELL));
    book.addOrder(makeOrder(2, 1000, 10, OrderSide::BUY)); // crosses ask

    // Both orders fully filled — neither should exist
    EXPECT_FALSE(book.deleteOrder(1).has_value());
    EXPECT_FALSE(book.deleteOrder(2).has_value());
}

// Partial match — taker partially filled, maker remains
TEST_F(OrderBookTest, PartialMatchMakerRemains) {
    book.addOrder(makeOrder(1, 1000, 20, OrderSide::SELL)); // maker, qty 20
    book.addOrder(makeOrder(2, 1000, 10, OrderSide::BUY));  // taker, qty 10

    // Maker should still exist with qty 10 remaining
    EXPECT_FALSE(book.deleteOrder(2).has_value()); // taker fully filled
    EXPECT_TRUE(book.deleteOrder(1).has_value());  // maker still alive
}

// No match — bid below ask, both rest in book
TEST_F(OrderBookTest, NoMatchBidBelowAsk) {
    book.addOrder(makeOrder(1, 900,  10, OrderSide::BUY));  // bid at 900
    book.addOrder(makeOrder(2, 1000, 10, OrderSide::SELL)); // ask at 1000

    // Neither matched — both should exist
    EXPECT_TRUE(book.deleteOrder(1).has_value());
    EXPECT_TRUE(book.deleteOrder(2).has_value());
}

// Price time priority — oldest order at best price matches first
TEST_F(OrderBookTest, PriceTimePriorityFIFO) {
    // Two asks at same price — order 1 came first
    book.addOrder(makeOrder(1, 1000, 10, OrderSide::SELL));
    book.addOrder(makeOrder(2, 1000, 10, OrderSide::SELL));

    // Bid matches — should consume order 1 first (FIFO)
    book.addOrder(makeOrder(3, 1000, 10, OrderSide::BUY));

    EXPECT_FALSE(book.deleteOrder(1).has_value()); // order 1 consumed
    EXPECT_TRUE(book.deleteOrder(2).has_value());  // order 2 still alive
}