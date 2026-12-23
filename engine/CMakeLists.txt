cmake_minimum_required(VERSION 3.22.1)

project(StrategosMaximumEngine LANGUAGES CXX)

option(STRATEGOS_BUILD_TESTS "Build native engine tests" OFF)
option(STRATEGOS_BUILD_FUZZERS "Build libFuzzer map-format targets (Clang only)" OFF)

add_subdirectory(core)

if(STRATEGOS_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_subdirectory(tests/native)
endif()

if(STRATEGOS_BUILD_FUZZERS AND NOT ANDROID)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "STRATEGOS_BUILD_FUZZERS requires Clang/libFuzzer")
    endif()
    target_compile_options(strategos_core PRIVATE -fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
    add_subdirectory(tests/fuzz)
endif()
