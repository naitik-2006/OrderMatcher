add_library(orderbook STATIC
    src/orderBook.cpp
    src/utility.cpp
)

target_include_directories(orderbook PUBLIC include)
