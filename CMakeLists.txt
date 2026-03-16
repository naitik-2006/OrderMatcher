cmake_minimum_required(VERSION 3.10)
project(OrderMatcher)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

add_executable(order_matcher
    src/main.cpp
    src/orderBook.cpp
    src/utility.cpp
)
