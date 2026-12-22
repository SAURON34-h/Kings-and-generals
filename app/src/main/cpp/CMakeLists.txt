cmake_minimum_required(VERSION 3.22.1)

project(strategos_android LANGUAGES CXX)

add_subdirectory(
    "${CMAKE_CURRENT_LIST_DIR}/../../../../engine"
    "${CMAKE_CURRENT_BINARY_DIR}/engine"
)

add_library(strategos_engine SHARED
    native_engine.cpp
)

target_compile_features(strategos_engine PRIVATE cxx_std_20)
target_compile_options(strategos_engine PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(strategos_engine PRIVATE
    strategos_core
)
