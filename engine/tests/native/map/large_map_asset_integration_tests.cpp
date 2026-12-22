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
    if (!loaded.ok() || dataset.province_map().province_count() != 200) {
        std::cerr << "native reader failed to load all 200 provinces\n"; return EXIT_FAILURE;
    }
    strategos::map::MapRenderMesh mesh;
    if (!strategos::map::MapMeshBuilder::Build(dataset, mesh).ok()) {
        std::cerr << "native mesh builder failed\n"; return EXIT_FAILURE;
    }
    if (mesh.fill_vertices.size() <= 800 || mesh.fill_indices.size() <= 1200 ||
        mesh.fill_indices.size() % 3U != 0U || mesh.boundary_indices.empty()) {
        std::cerr << "organic map mesh is malformed or unexpectedly small\n"; return EXIT_FAILURE;
    }
    std::cout << "Loaded and triangulated 200 organic provinces; vertices="
              << mesh.fill_vertices.size() << ", triangles=" << mesh.fill_indices.size()/3U << ".\n";
    return EXIT_SUCCESS;
}
