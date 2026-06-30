# Matching Loop Explicit Branching vs `std::min`

## Context
Previously, the matching loops in `_addBidOrder` and `_addAskOrder` used `std::min` to compute the trade volume:
```cpp
const Volume fill = std::min(order.quantity, best_order.quantity);
order.quantity -= fill;
best_order.quantity -= fill;

if (best_order.quantity == 0) { ... }
```

## Decision
We replaced this with an explicit 2-way branch between a **Full-Fill** and a **Partial-Fill**:
```cpp
if (order.quantity >= contra.quantity) {
    // Full Fill (Resting order is consumed entirely)
    ...
} else {
    // Partial Fill (Incoming order is consumed entirely)
    ...
}
```

## Reasoning

1. **Eliminating Unnecessary Math & State Transitions:**
   In the `std::min` implementation, `best_order.quantity -= fill` was calculated and executed, bringing the resting order's volume to `0`. However, inside the `if (best_order.quantity == 0)` block, we immediately call `deleteOrder()`, completely destroying the node. We wasted CPU cycles updating a variable that is immediately thrown away. By branching explicitly, the partial-fill path never calls `deleteOrder`, and the full-fill path never calculates `best_order.quantity = 0`.

2. **Branch Predictability & Data Dependencies:**
   `std::min` requires a Conditional Move (`cmov`) or branch to determine the minimum, creating a data-dependency pipeline stall. By explicitly branching using `if (order >= contra)`, the modern CPU's branch predictor will rapidly recognize patterns (e.g., sweeping through a deep book results in consecutive Full-Fills, ending with a single Partial-Fill). The CPU successfully executes speculatively down the predicted tree, maximizing Instructions Per Cycle (IPC).

3. **Logical Safety:**
   As seen in the `m_totalVolume` bug, zeroing out variables *before* the cleanup functions execute can lead to broken assumptions (e.g. `deleteOrder` failing to subtract the correct volume because it read `0`). Explicit branches isolate the state boundaries cleanly.
