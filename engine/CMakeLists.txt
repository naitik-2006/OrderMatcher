cmake_minimum_required(VERSION 3.14)

add_library(engine STATIC
    src/engine_runner.cpp
)

target_include_directories(engine
    PUBLIC  include                                      # engine/include/
    PRIVATE ${CMAKE_SOURCE_DIR}/orderbook/include
    PRIVATE ${CMAKE_SOURCE_DIR}/gateway/include
)

target_link_libraries(engine PRIVATE orderbook gateway)
