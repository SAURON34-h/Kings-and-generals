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

set(STRATEGOS_LARGE_MAP_SOURCE
    "${STRATEGOS_REPOSITORY_ROOT}/assets/maps/examples/large_region_180.geojson"
)
set(STRATEGOS_LARGE_MAP_ASSET
    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/large_region_180.stgmap"
)
add_test(
    NAME strategos_generate_large_map_fixture
    COMMAND "${Python3_EXECUTABLE}"
        "${STRATEGOS_REPOSITORY_ROOT}/tools/map_compiler.py"
        --input "${STRATEGOS_LARGE_MAP_SOURCE}"
        --terrains "${STRATEGOS_REPOSITORY_ROOT}/assets/maps/examples/large_region_180.terrains.json"
        --output "${STRATEGOS_LARGE_MAP_ASSET}"
)
set_tests_properties(strategos_generate_large_map_fixture
    PROPERTIES FIXTURES_SETUP strategos_large_map_compiled)
add_test(
    NAME strategos_large_map_asset_integration
    COMMAND strategos_large_map_asset_integration_tests "${STRATEGOS_LARGE_MAP_ASSET}"
)
set_tests_properties(strategos_large_map_asset_integration
    PROPERTIES FIXTURES_REQUIRED strategos_large_map_compiled)

set(STRATEGOS_BUNDLED_MAP_ASSET
    "${STRATEGOS_REPOSITORY_ROOT}/app/src/main/assets/maps/large_region_180.stgmap"
)
add_test(
    NAME strategos_bundled_map_asset_integration
    COMMAND strategos_large_map_asset_integration_tests "${STRATEGOS_BUNDLED_MAP_ASSET}"
)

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
target_compile_features(strategos_stgmap02_package_integration_tests PRIVATE cxx_std_20)
target_compile_options(strategos_stgmap02_package_integration_tests PRIVATE -Wall -Wextra -Wpedantic)

set(STRATEGOS_STGMAP02_STRESS_PACKAGE
    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/stgmap02_stress_7000"
)
add_test(
    NAME strategos_generate_stgmap02_stress_package
    COMMAND "${Python3_EXECUTABLE}"
        "${STRATEGOS_REPOSITORY_ROOT}/tools/generate_stgmap02_stress_fixture.py"
        --output "${STRATEGOS_STGMAP02_STRESS_PACKAGE}"
)
set_tests_properties(strategos_generate_stgmap02_stress_package
    PROPERTIES FIXTURES_SETUP strategos_stgmap02_stress_package
)
add_test(
    NAME strategos_stgmap02_package_integration
    COMMAND strategos_stgmap02_package_integration_tests
        "${STRATEGOS_STGMAP02_STRESS_PACKAGE}" 7000
)
set_tests_properties(strategos_stgmap02_package_integration
    PROPERTIES FIXTURES_REQUIRED strategos_stgmap02_stress_package
)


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
    PROPERTIES FIXTURES_REQUIRED strategos_stgmap02_stress_package)
