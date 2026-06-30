# Total Volume Tracking and Double Subtraction

## Context
Each price level in the OrderBook explicitly maintains an `m_totalVolume` member. This tracks the sum of `quantity` across all matching resting limit orders. 

During the latest restructuring of the fast-path matching loops inside `_addBidOrder` and `_addAskOrder`, we originally implemented:
```cpp
if (order.quantity >= contra.quantity) {
    const Volume fill = contra.quantity;
    order.quantity -= fill;
    price_level.reduceVolume(fill);         // Explicit loop subtraction

    m_orderMap.erase(contra.id);
    price_level.deleteOrder(m_orderPool);   // Inner subtraction
    m_orderPool.free(headIdx);
}
```

## Problem (Integer Underflow)
In `PriceLevel::deleteOrder(OrderPool&)`, the function is natively responsible for deducting the tracked volume:
```cpp
m_totalVolume -= head_node.quantity;
```

This meant that during a `Full-Fill` event (which happens hundreds of thousands of times per second), the `fill` size was subtracted TWICE from `m_totalVolume`, causing the `uint32_t Volume` variable to silently underflow wrap around to ~4 Billion (`UINT32_MAX`). If any internal logging or end-user L2 orderbook feeds analyzed `totalVolume()`, the results would be corrupt.

## Decision
The bug was fixed by removing the manual `price_level.reduceVolume(fill)` call *only* during the Full-Fill condition in the matching loops. 

Because `price_level.deleteOrder(m_orderPool)` is strictly required to unspool the linked-list node anyway, that member function assumes sole responsibility for dropping the volume, perfectly syncing the mathematical and structural drop in exactly 1 instruction. 
`reduceVolume` is now correctly reserved exclusively for the `Partial-Fill` branches, where the node itself is not destructed.
