# Design Decisions

This document outlines the key design decisions made during the development of the Order Matching Engine, including the rationale behind each choice.

## Performance Optimizations

### Avoiding Virtual Table Lookup Penalty
To avoid the penalty of vtable table lookup, we implement all core functionality within the `OrderBook` class itself without using polymorphism or inheritance for the engine's hot path.

### Pass-by-Value vs. Reference (Performance Doubling)
In Release mode, benchmarks showed that passing `Order` objects by value in the `addOrder` and related functions resulted in roughly double the performance compared to passing by `const reference`. 
The primary reasons are:
1. **Move Semantics:** Pass-by-value allows the function to use `std::move` to move the object directly into the internal `std::list` without an extra copy.
2. **Register Allocation:** For small structs like `Order`, passing by value allows the compiler to pass the data through registers rather than as a memory address, avoiding an indirection during lookup.
3. **Compiler Elision:** It gives the compiler more freedom for optimization techniques like RVO (Return Value Optimization).

### Debug-only Integrity Tracking
We use static variables like `totalOrdersAdded` and `currentOrderCount` to monitor the internal consistency of the book. These are wrapped in `#ifndef NDEBUG` macros to ensure they are completely stripped away in Release builds. 
- This ensures zero memory and instruction overhead in production while giving high observability during debugging and testing.

- According to online source, trade cancel has high priority compared to the trade execution
- Using template instead of class argument for the price level allows us to use different memory pool for different price level without saving the size inside the price level object
- Currently we are allocation only some fixed size, but we can change it like the implementation of the deque of multi level page threading to allocate the additional space in case of busy market
- Why to preffer placement new over new operator?