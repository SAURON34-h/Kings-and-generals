cmake_minimum_required(VERSION 3.22.1)

project(strategos_android LANGUAGES CXX)

add_subdirectory(
    "${CMAKE_CURRENT_LIST_DIR}/../../../../engine"
    "${CMAKE_CURRENT_BINARY_DIR}/engine"
)

find_library(GLES3_LIBRARY GLESv3 REQUIRED)
find_library(ANDROID_LOG_LIBRARY log REQUIRED)
find_library(ANDROID_LIBRARY android REQUIRED)

add_library(strategos_engine SHARED
    native_engine.cpp
    map_renderer.cpp
    android_asset_layer_payload_source.cpp
)

target_compile_features(strategos_engine PRIVATE cxx_std_20)
target_compile_options(strategos_engine PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wshadow
)

target_link_libraries(strategos_engine PRIVATE
    strategos_core
    ${GLES3_LIBRARY}
    ${ANDROID_LOG_LIBRARY}
    ${ANDROID_LIBRARY}
)
