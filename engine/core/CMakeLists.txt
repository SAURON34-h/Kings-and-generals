add_library(strategos_core STATIC
    src/map/province_map.cpp
    src/map/map_dataset.cpp
    src/map/map_binary_reader.cpp
    src/map/stgmap02_manifest_reader.cpp
    src/map/stgmap02_chunk_reader.cpp
    src/map/stgmap02_chunk_cache.cpp
    src/map/stgtop02_topology_reader.cpp
    src/map/ownership_borders.cpp
    src/map/map_mesh_builder.cpp
    src/map/province_hit_tester.cpp
    src/map/stgmap02_chunk_selector.cpp
)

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
