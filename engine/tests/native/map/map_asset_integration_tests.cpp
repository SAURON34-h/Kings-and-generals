#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_mesh_builder.hpp"

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace {

void Fail(const std::string& message) {
    std::cerr << "FAILED: " << message << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        Fail("expected the generated .stgmap path");
        return EXIT_FAILURE;
    }

    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        Fail("could not open generated map asset");
        return EXIT_FAILURE;
    }

    const auto begin = std::istreambuf_iterator<char>{input};
    const auto end = std::istreambuf_iterator<char>{};
    const std::vector<char> raw_bytes(begin, end);
    if (raw_bytes.empty()) {
        Fail("generated map asset is empty");
        return EXIT_FAILURE;
    }

    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw_bytes.data()), raw_bytes.size());
    strategos::map::MapDataset dataset;
    const auto loaded = strategos::map::MapBinaryReader::Load(bytes, dataset);
    if (!loaded.ok()) {
        Fail("C++ MapBinaryReader rejected the compiler output");
        return EXIT_FAILURE;
    }

    if (dataset.province_map().province_count() != 3) {
        Fail("expected three provinces from the GeoJSON fixture");
        return EXIT_FAILURE;
    }
    if (!dataset.province_map().AreAdjacent(0, 1) ||
        !dataset.province_map().AreAdjacent(1, 0) ||
        dataset.province_map().AreAdjacent(0, 2)) {
        Fail("compiled province adjacency does not match shared borders");
        return EXIT_FAILURE;
    }
    if (dataset.province_map().FindProvince(0)->owner_id != 1 ||
        dataset.province_map().FindProvince(2)->owner_id != 2) {
        Fail("starting ownership metadata was not preserved");
        return EXIT_FAILURE;
    }
    if (dataset.Rings(2).size() != 2) {
        Fail("MultiPolygon island geometry was not preserved");
        return EXIT_FAILURE;
    }

    strategos::map::MapRenderMesh mesh;
    const auto built = strategos::map::MapMeshBuilder::Build(dataset, mesh);
    if (!built.ok()) {
        Fail("native mesh builder could not triangulate compiled geometry");
        return EXIT_FAILURE;
    }
    if (mesh.fill_vertices.size() != 16 ||
        mesh.fill_indices.size() != 24 ||
        mesh.boundary_vertices.size() != 32) {
        Fail("unexpected native mesh counts for the generated fixture");
        return EXIT_FAILURE;
    }

    std::cout << "Generated map asset loaded and triangulated by the native core.\n";
    return EXIT_SUCCESS;
}
