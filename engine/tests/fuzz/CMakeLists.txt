add_executable(strategos_map_format_fuzzer map_format_fuzzer.cpp)
target_link_libraries(strategos_map_format_fuzzer PRIVATE strategos_core)
target_compile_features(strategos_map_format_fuzzer PRIVATE cxx_std_20)
target_compile_options(strategos_map_format_fuzzer PRIVATE
    -fsanitize=fuzzer-no-link,address,undefined
    -fno-omit-frame-pointer
    -Wall -Wextra -Wpedantic
)
target_link_options(strategos_map_format_fuzzer PRIVATE
    -fsanitize=fuzzer,address,undefined
)
