add_executable(strategos_core_tests
    map/province_map_tests.cpp
)

target_link_libraries(strategos_core_tests PRIVATE strategos_core)
target_compile_features(strategos_core_tests PRIVATE cxx_std_20)

target_compile_options(strategos_core_tests PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_test(NAME strategos_core_tests COMMAND strategos_core_tests)
