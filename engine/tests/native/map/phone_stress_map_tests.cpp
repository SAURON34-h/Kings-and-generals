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
    if (argc != 2) return EXIT_FAILURE;
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) return EXIT_FAILURE;
    const std::vector<char> raw{std::istreambuf_iterator<char>{input},
                                std::istreambuf_iterator<char>{}};
    if (raw.empty()) return EXIT_FAILURE;
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw.data()), raw.size());
    strategos::map::MapDataset dataset;
    if (!strategos::map::MapBinaryReader::Load(bytes, dataset).ok() ||
        dataset.province_map().province_count() != 7000) {
        std::cerr << "7000-province STGMAP01 fixture failed to load\n";
        return EXIT_FAILURE;
    }
    strategos::map::MapRenderMesh mesh;
    if (!strategos::map::MapMeshBuilder::Build(dataset, mesh).ok()) {
        std::cerr << "7000-province fixture failed mesh construction\n";
        return EXIT_FAILURE;
    }
    std::cout << "STGMAP01 stress fixture: 7000 provinces, "
              << mesh.fill_vertices.size() << " vertices, "
              << mesh.fill_indices.size() << " fill indices, "
              << raw.size() << " source bytes.\n";
    return EXIT_SUCCESS;
}
