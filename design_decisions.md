# Design Decisions

This document outlines the key design decisions made during the development of the Order Matching Engine, including the rationale behind each choice.

## Performance Optimizations

### Avoiding Virtual Table Lookup Penalty
To avoid the penalty of vtable table lookup, we are trying to implement all things inside the main class only.

This approach ensures direct method calls without the overhead of virtual function resolution, improving execution speed in performance-critical sections of the order matching logic.