cmake_minimum_required(VERSION 3.22.1)

project(StrategosMaximumEngine LANGUAGES CXX)

option(STRATEGOS_BUILD_TESTS "Build native engine tests" OFF)

add_subdirectory(core)

if(STRATEGOS_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_subdirectory(tests/native)
endif()
