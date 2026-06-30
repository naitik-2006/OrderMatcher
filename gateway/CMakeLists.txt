cmake_minimum_required(VERSION 3.14)

add_library(gateway STATIC
    src/order_gateway.cpp
    src/market_gateway.cpp
)

target_include_directories(gateway
    PUBLIC  include                                      # gateway/include/
    PRIVATE ${CMAKE_SOURCE_DIR}/orderbook/include        # order.hpp, trade.hpp, spsc_queue.hpp, etc.
)

target_link_libraries(gateway PRIVATE orderbook)

# On Windows, link against Winsock2 for TCP and UDP socket APIs
if (WIN32)
    target_link_libraries(gateway PRIVATE ws2_32)
endif()
