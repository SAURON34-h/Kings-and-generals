add_library(strategos_core STATIC
    src/map/province_map.cpp
    src/map/province_selection_read_model.cpp
    src/map/map_dataset.cpp
    src/map/stgmap02_manifest_reader.cpp
    src/map/stgmap02_chunk_reader.cpp
    src/map/stgmap02_chunk_cache.cpp
    src/map/stgtop02_topology_reader.cpp
    src/map/ownership_borders.cpp
    src/map/province_hit_tester.cpp
    src/map/stgmap02_chunk_selector.cpp
    src/map/map_layer_descriptor.cpp
    src/map/map_layer_catalog_reader.cpp
    src/map/map_layer_catalog_writer.cpp
    src/map/layer_package_publisher.cpp
    src/map/sha256.cpp
    src/map/layer_payload_verifier.cpp
    src/map/layer_package_preflight.cpp
    src/map/map_layer_runtime_contract.cpp
)

# STGMAP01 is retained only for host-side legacy fixture compatibility and tests.
# The Android runtime builds only the active STGMAP02 path.
if(NOT ANDROID)
    target_sources(strategos_core PRIVATE
        src/map/map_binary_reader.cpp
        src/map/map_mesh_builder.cpp
    )
endif()

if(UNIX AND NOT ANDROID)
    target_sources(strategos_core PRIVATE
        src/map/posix_atomic_layer_package_sink.cpp
        src/map/posix_active_layer_package_reader.cpp
    )
endif()

target_include_directories(strategos_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(strategos_core PUBLIC cxx_std_20)

target_compile_options(strategos_core PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wshadow
)

set_target_properties(strategos_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

if(STRATEGOS_BUILD_FUZZERS)
    target_compile_options(strategos_core PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
