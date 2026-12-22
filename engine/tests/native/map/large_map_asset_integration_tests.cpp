#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_mesh_builder.hpp"
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "expected large map path\n"; return EXIT_FAILURE; }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) { std::cerr << "could not open large map\n"; return EXIT_FAILURE; }
    const auto begin = std::istreambuf_iterator<char>{input};
    const auto end = std::istreambuf_iterator<char>{};
    const std::vector<char> raw(begin, end);
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw.data()), raw.size());
    strategos::map::MapDataset dataset;
    const auto loaded = strategos::map::MapBinaryReader::Load(bytes, dataset);
    if (!loaded.ok() || dataset.province_map().province_count() != 180) {
        std::cerr << "native reader failed to load all 180 provinces\n"; return EXIT_FAILURE;
    }
    strategos::map::MapRenderMesh mesh;
    if (!strategos::map::MapMeshBuilder::Build(dataset, mesh).ok()) {
        std::cerr << "native mesh builder failed\n"; return EXIT_FAILURE;
    }
    if (mesh.fill_vertices.size() != 720 || mesh.fill_indices.size() != 1080 ||
        mesh.boundary_vertices.size() != 1440) {
        std::cerr << "unexpected large-map mesh counts\n"; return EXIT_FAILURE;
    }
    std::cout << "Loaded and triangulated 180 provinces from compiled asset.\n";
    return EXIT_SUCCESS;
}
