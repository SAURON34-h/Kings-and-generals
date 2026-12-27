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

add_executable(strategos_province_selection_read_model_tests map/province_selection_read_model_tests.cpp)
target_link_libraries(strategos_province_selection_read_model_tests PRIVATE strategos_core)
target_compile_features(strategos_province_selection_read_model_tests PRIVATE cxx_std_20)
target_compile_options(strategos_province_selection_read_model_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_province_selection_read_model_tests COMMAND strategos_province_selection_read_model_tests)

add_executable(strategos_stgmap02_manifest_tests
    map/stgmap02_manifest_reader_tests.cpp
)
target_link_libraries(strategos_stgmap02_manifest_tests PRIVATE strategos_core)
target_compile_features(strategos_stgmap02_manifest_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_manifest_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_stgmap02_manifest_tests COMMAND strategos_stgmap02_manifest_tests)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(strategos_map_asset_integration_tests
    map/map_asset_integration_tests.cpp
)

target_link_libraries(strategos_map_asset_integration_tests PRIVATE strategos_core)
target_compile_features(strategos_map_asset_integration_tests PRIVATE cxx_std_20)
target_compile_options(strategos_map_asset_integration_tests PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

get_filename_component(
    STRATEGOS_REPOSITORY_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../../.."
    ABSOLUTE
)
set(STRATEGOS_MAP_SOURCE
    "${STRATEGOS_REPOSITORY_ROOT}/assets/maps/examples/mini_world.geojson"
)
set(STRATEGOS_TERRAIN_SOURCE
    "${STRATEGOS_REPOSITORY_ROOT}/assets/maps/examples/terrains.json"
)
set(STRATEGOS_MAP_ASSET
    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/mini_world.stgmap"
)

add_test(
    NAME strategos_generate_map_fixture
    COMMAND "${Python3_EXECUTABLE}"
        "${STRATEGOS_REPOSITORY_ROOT}/tools/map_compiler.py"
        --input "${STRATEGOS_MAP_SOURCE}"
        --terrains "${STRATEGOS_TERRAIN_SOURCE}"
        --output "${STRATEGOS_MAP_ASSET}"
)
set_tests_properties(strategos_generate_map_fixture
    PROPERTIES FIXTURES_SETUP strategos_compiled_map)

add_test(
    NAME strategos_map_asset_integration
    COMMAND strategos_map_asset_integration_tests "${STRATEGOS_MAP_ASSET}"
)
set_tests_properties(strategos_map_asset_integration
    PROPERTIES FIXTURES_REQUIRED strategos_compiled_map)

add_executable(strategos_large_map_asset_integration_tests
    map/large_map_asset_integration_tests.cpp
)
target_link_libraries(strategos_large_map_asset_integration_tests PRIVATE strategos_core)
target_compile_features(strategos_large_map_asset_integration_tests PRIVATE cxx_std_20)
target_compile_options(strategos_large_map_asset_integration_tests PRIVATE -Wall -Wextra -Wpedantic)

set(STRATEGOS_ORGANIC_MAP_WORK "${CMAKE_CURRENT_BINARY_DIR}/fixtures/organic_200")
set(STRATEGOS_LARGE_MAP_ASSET "${STRATEGOS_ORGANIC_MAP_WORK}/organic_200.stgmap")
set(STRATEGOS_ORGANIC_STGMAP02 "${STRATEGOS_ORGANIC_MAP_WORK}/organic_200_stgmap02")
add_test(NAME strategos_generate_organic_200_map
 COMMAND "${Python3_EXECUTABLE}" "${STRATEGOS_REPOSITORY_ROOT}/tools/generate_organic_200_map.py" --output-dir "${STRATEGOS_ORGANIC_MAP_WORK}")
set_tests_properties(strategos_generate_organic_200_map PROPERTIES FIXTURES_SETUP strategos_organic_200_map)
add_test(NAME strategos_organic_200_stgmap01_integration
 COMMAND strategos_large_map_asset_integration_tests "${STRATEGOS_LARGE_MAP_ASSET}")
set_tests_properties(strategos_organic_200_stgmap01_integration PROPERTIES FIXTURES_REQUIRED strategos_organic_200_map)

set(STRATEGOS_ORGANIC_400_WORK "${CMAKE_CURRENT_BINARY_DIR}/fixtures/organic_400")
set(STRATEGOS_ORGANIC_400_STGMAP02 "${STRATEGOS_ORGANIC_400_WORK}/organic_400_stgmap02")
add_test(NAME strategos_generate_organic_400_map
 COMMAND "${Python3_EXECUTABLE}" "${STRATEGOS_REPOSITORY_ROOT}/tools/generate_organic_400_map.py"
 --output-dir "${STRATEGOS_ORGANIC_400_WORK}")
set_tests_properties(strategos_generate_organic_400_map PROPERTIES FIXTURES_SETUP strategos_organic_400_map)
add_test(NAME strategos_organic_400_stgmap02_integration
 COMMAND strategos_stgmap02_package_integration_tests "${STRATEGOS_ORGANIC_400_STGMAP02}" 400)
set_tests_properties(strategos_organic_400_stgmap02_integration PROPERTIES FIXTURES_REQUIRED strategos_organic_400_map)

add_executable(strategos_stgtop02_topology_tests
    map/stgtop02_topology_reader_tests.cpp
)
target_link_libraries(strategos_stgtop02_topology_tests PRIVATE strategos_core)
target_compile_features(strategos_stgtop02_topology_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgtop02_topology_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_stgtop02_topology_tests COMMAND strategos_stgtop02_topology_tests)

add_executable(strategos_map_benchmark map/map_benchmark.cpp)
target_link_libraries(strategos_map_benchmark PRIVATE strategos_core)
target_compile_features(strategos_map_benchmark PRIVATE cxx_std_20)
target_compile_options(strategos_map_benchmark PRIVATE -Wall -Wextra -Wpedantic)

add_executable(strategos_stgmap02_chunk_tests
    map/stgmap02_chunk_reader_tests.cpp
)
target_link_libraries(strategos_stgmap02_chunk_tests PRIVATE strategos_core)
target_compile_features(strategos_stgmap02_chunk_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_chunk_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_stgmap02_chunk_tests COMMAND strategos_stgmap02_chunk_tests)

add_executable(strategos_stgmap02_package_integration_tests
    map/stgmap02_package_integration_tests.cpp
)
target_link_libraries(strategos_stgmap02_package_integration_tests PRIVATE strategos_core)
target_include_directories(strategos_stgmap02_package_integration_tests PRIVATE
    "${STRATEGOS_REPOSITORY_ROOT}/app/src/main/cpp/third_party"
)
target_compile_features(strategos_stgmap02_package_integration_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_package_integration_tests PRIVATE -Wall -Wextra -Wpedantic)

set(STRATEGOS_STGMAP02_STRESS_PACKAGE "${STRATEGOS_ORGANIC_STGMAP02}")
add_test(NAME strategos_organic_200_stgmap02_integration
 COMMAND strategos_stgmap02_package_integration_tests "${STRATEGOS_ORGANIC_STGMAP02}" 200)
set_tests_properties(strategos_organic_200_stgmap02_integration PROPERTIES FIXTURES_REQUIRED strategos_organic_200_map)

add_executable(strategos_stgmap02_chunk_cache_tests
    map/stgmap02_chunk_cache_tests.cpp
)
target_link_libraries(strategos_stgmap02_chunk_cache_tests PRIVATE strategos_core)
target_compile_features(strategos_stgmap02_chunk_cache_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_chunk_cache_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_stgmap02_chunk_cache_tests COMMAND strategos_stgmap02_chunk_cache_tests)

add_executable(strategos_province_hit_tester_tests map/province_hit_tester_tests.cpp)
target_link_libraries(strategos_province_hit_tester_tests PRIVATE strategos_core)
target_compile_features(strategos_province_hit_tester_tests PRIVATE cxx_std_20)
target_compile_options(strategos_province_hit_tester_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_province_hit_tester_tests COMMAND strategos_province_hit_tester_tests)

add_executable(strategos_stgmap02_chunk_selector_tests map/stgmap02_chunk_selector_tests.cpp)
target_link_libraries(strategos_stgmap02_chunk_selector_tests PRIVATE strategos_core)
target_compile_features(strategos_stgmap02_chunk_selector_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_chunk_selector_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(
    NAME strategos_stgmap02_chunk_selector_tests
    COMMAND strategos_stgmap02_chunk_selector_tests "${STRATEGOS_STGMAP02_STRESS_PACKAGE}"
)
set_tests_properties(strategos_stgmap02_chunk_selector_tests
    PROPERTIES FIXTURES_REQUIRED strategos_organic_200_map)

add_executable(strategos_map_layer_runtime_contract_tests map/map_layer_descriptor_tests.cpp)
target_link_libraries(strategos_map_layer_runtime_contract_tests PRIVATE strategos_core)
target_compile_features(strategos_map_layer_runtime_contract_tests PRIVATE cxx_std_20)
target_compile_options(strategos_map_layer_runtime_contract_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_map_layer_runtime_contract_tests COMMAND strategos_map_layer_runtime_contract_tests)

add_executable(strategos_map_layer_catalog_reader_tests map/map_layer_catalog_reader_tests.cpp)
target_link_libraries(strategos_map_layer_catalog_reader_tests PRIVATE strategos_core)
target_compile_features(strategos_map_layer_catalog_reader_tests PRIVATE cxx_std_20)
target_compile_options(strategos_map_layer_catalog_reader_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_map_layer_catalog_reader_tests COMMAND strategos_map_layer_catalog_reader_tests)

add_executable(strategos_sha256_tests map/sha256_tests.cpp)
target_link_libraries(strategos_sha256_tests PRIVATE strategos_core)
target_compile_features(strategos_sha256_tests PRIVATE cxx_std_20)
target_compile_options(strategos_sha256_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_sha256_tests COMMAND strategos_sha256_tests)

add_executable(strategos_layer_payload_verifier_tests map/layer_payload_verifier_tests.cpp)
target_link_libraries(strategos_layer_payload_verifier_tests PRIVATE strategos_core)
target_compile_features(strategos_layer_payload_verifier_tests PRIVATE cxx_std_20)
target_compile_options(strategos_layer_payload_verifier_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_layer_payload_verifier_tests COMMAND strategos_layer_payload_verifier_tests)

add_executable(strategos_layer_package_preflight_tests map/layer_package_preflight_tests.cpp)
target_link_libraries(strategos_layer_package_preflight_tests PRIVATE strategos_core)
target_compile_features(strategos_layer_package_preflight_tests PRIVATE cxx_std_20)
target_compile_options(strategos_layer_package_preflight_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_layer_package_preflight_tests COMMAND strategos_layer_package_preflight_tests)

add_executable(strategos_map_layer_catalog_writer_tests map/map_layer_catalog_writer_tests.cpp)
target_link_libraries(strategos_map_layer_catalog_writer_tests PRIVATE strategos_core)
target_compile_features(strategos_map_layer_catalog_writer_tests PRIVATE cxx_std_20)
target_compile_options(strategos_map_layer_catalog_writer_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_map_layer_catalog_writer_tests COMMAND strategos_map_layer_catalog_writer_tests)

add_executable(strategos_layer_package_publisher_tests map/layer_package_publisher_tests.cpp)
target_link_libraries(strategos_layer_package_publisher_tests PRIVATE strategos_core)
target_compile_features(strategos_layer_package_publisher_tests PRIVATE cxx_std_20)
target_compile_options(strategos_layer_package_publisher_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME strategos_layer_package_publisher_tests COMMAND strategos_layer_package_publisher_tests)

if(UNIX)
    add_executable(strategos_posix_atomic_layer_package_sink_tests map/posix_atomic_layer_package_sink_tests.cpp)
    target_link_libraries(strategos_posix_atomic_layer_package_sink_tests PRIVATE strategos_core)
    target_compile_features(strategos_posix_atomic_layer_package_sink_tests PRIVATE cxx_std_20)
    target_compile_options(strategos_posix_atomic_layer_package_sink_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME strategos_posix_atomic_layer_package_sink_tests COMMAND strategos_posix_atomic_layer_package_sink_tests)
endif()

if(UNIX)
    add_executable(strategos_posix_active_layer_package_reader_tests map/posix_active_layer_package_reader_tests.cpp)
    target_link_libraries(strategos_posix_active_layer_package_reader_tests PRIVATE strategos_core)
    target_compile_features(strategos_posix_active_layer_package_reader_tests PRIVATE cxx_std_20)
    target_compile_options(strategos_posix_active_layer_package_reader_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME strategos_posix_active_layer_package_reader_tests COMMAND strategos_posix_active_layer_package_reader_tests)
endif()


if(STRATEGOS_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "STRATEGOS_BUILD_FUZZERS requires Clang with libFuzzer")
    endif()
    add_executable(strategos_map_reader_fuzzer fuzz/map_reader_fuzz.cpp)
    target_link_libraries(strategos_map_reader_fuzzer PRIVATE strategos_core)
    target_compile_features(strategos_map_reader_fuzzer PRIVATE cxx_std_20)
    target_compile_options(strategos_map_reader_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic)
    target_link_options(strategos_map_reader_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
