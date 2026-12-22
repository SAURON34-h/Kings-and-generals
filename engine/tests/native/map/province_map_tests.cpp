#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_camera.hpp"
#include "strategos/map/map_dataset.hpp"
#include "strategos/map/map_mesh_builder.hpp"
#include "strategos/map/ownership_borders.hpp"
#include "strategos/map/province_map.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using strategos::map::DatasetValidationCode;
using strategos::map::MapBinaryReader;
using strategos::map::MapDataset;
using strategos::map::MapLoadCode;
using strategos::map::MapPoint;
using strategos::map::PolygonRing;
using strategos::map::ProvinceId;
using strategos::map::ProvinceMap;
using strategos::map::ProvinceRecord;
using strategos::map::ProvinceShape;
using strategos::map::TerrainDefinition;

[[nodiscard]] bool Expect(
    const bool condition,
    const std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        return false;
    }
    return true;
}

void AppendU16(std::vector<std::byte>& bytes, const std::uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value & 0xFFU));
    bytes.push_back(static_cast<std::byte>((value >> 8U) & 0xFFU));
}

void AppendU32(std::vector<std::byte>& bytes, const std::uint32_t value) {
    for (unsigned shift = 0; shift < 32U; shift += 8U) {
        bytes.push_back(static_cast<std::byte>((value >> shift) & 0xFFU));
    }
}

void AppendI16(std::vector<std::byte>& bytes, const std::int16_t value) {
    AppendU16(bytes, std::bit_cast<std::uint16_t>(value));
}

void AppendFloat(std::vector<std::byte>& bytes, const float value) {
    AppendU32(bytes, std::bit_cast<std::uint32_t>(value));
}

[[nodiscard]] std::vector<std::byte> MakeValidMapBytes() {
    std::vector<std::byte> bytes;
    constexpr char magic[] = "STGMAP01";
    for (std::size_t i = 0; i < sizeof(magic) - 1; ++i) {
        bytes.push_back(static_cast<std::byte>(magic[i]));
    }

    AppendU16(bytes, 1);  // Format version.
    AppendU16(bytes, 0);  // Reserved.
    AppendU32(bytes, 2);  // Provinces.
    AppendU32(bytes, 2);  // Adjacency IDs.
    AppendU32(bytes, 1);  // Terrains.
    AppendU32(bytes, 2);  // Province shapes.
    AppendU32(bytes, 2);  // Rings.
    AppendU32(bytes, 6);  // Vertices.

    // Province records.
    AppendU32(bytes, 0); AppendU32(bytes, 1); AppendU32(bytes, 0);
    AppendU16(bytes, 1); AppendU16(bytes, 1); AppendU32(bytes, 0);
    AppendU32(bytes, 1); AppendU32(bytes, 1); AppendU32(bytes, 1);
    AppendU16(bytes, 1); AppendU16(bytes, 1); AppendU32(bytes, 0);

    // Symmetric adjacency.
    AppendU32(bytes, 1);
    AppendU32(bytes, 0);

    // Terrain.
    AppendU16(bytes, 1);
    AppendU16(bytes, 100);
    AppendI16(bytes, 0);
    AppendU16(bytes, 0);
    AppendU32(bytes, 0x808080FFU);

    // Province shape records.
    AppendU32(bytes, 0); AppendU32(bytes, 0); AppendU16(bytes, 1); AppendU16(bytes, 0);
    AppendU32(bytes, 1); AppendU32(bytes, 1); AppendU16(bytes, 1); AppendU16(bytes, 0);

    // Polygon rings.
    AppendU32(bytes, 0); AppendU32(bytes, 3); AppendU32(bytes, 0);
    AppendU32(bytes, 3); AppendU32(bytes, 3); AppendU32(bytes, 0);

    // Two simple triangular province polygons.
    AppendFloat(bytes, 0.0F); AppendFloat(bytes, 0.0F);
    AppendFloat(bytes, 1.0F); AppendFloat(bytes, 0.0F);
    AppendFloat(bytes, 0.0F); AppendFloat(bytes, 1.0F);
    AppendFloat(bytes, 1.0F); AppendFloat(bytes, 0.0F);
    AppendFloat(bytes, 2.0F); AppendFloat(bytes, 0.0F);
    AppendFloat(bytes, 2.0F); AppendFloat(bytes, 1.0F);
    return bytes;
}

[[nodiscard]] bool TestValidMapLoadsAndQueries() {
    constexpr ProvinceRecord provinces[] = {
        {0, 1, 0, 1, 2, 0},
        {1, 1, 1, 2, 1, 0},
        {2, 2, 3, 1, 3, 0}
    };
    constexpr ProvinceId adjacency[] = {1, 0, 2, 1};

    ProvinceMap map;
    const auto result = map.Load(provinces, adjacency);

    return Expect(result.ok(), "valid map should load") &&
           Expect(map.province_count() == 3, "province count should be three") &&
           Expect(map.FindProvince(1) != nullptr, "province one should exist") &&
           Expect(map.FindProvince(3) == nullptr, "unknown province should not exist") &&
           Expect(map.AreAdjacent(0, 1), "province zero should neighbour one") &&
           Expect(!map.AreAdjacent(0, 2), "province zero should not neighbour two") &&
           Expect(map.Neighbours(1).size() == 2, "province one should have two neighbours");
}

[[nodiscard]] bool TestRejectsAsymmetricAdjacency() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {1};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == strategos::map::MapValidationCode::kAsymmetricAdjacency,
        "asymmetric adjacency should be rejected");
}

[[nodiscard]] bool TestRejectsUnsortedNeighbours() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 2, 0, 0},
        {1, 0, 2, 1, 0, 0},
        {2, 0, 3, 1, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {2, 1, 0, 0};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == strategos::map::MapValidationCode::kNeighboursNotSortedUnique,
        "unsorted neighbours should be rejected");
}

[[nodiscard]] bool TestFailedLoadPreservesExistingMap() {
    constexpr ProvinceRecord valid_provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 1, 0, 0}
    };
    constexpr ProvinceId valid_adjacency[] = {1, 0};

    constexpr ProvinceRecord invalid_provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 0}
    };
    constexpr ProvinceId invalid_adjacency[] = {1};

    ProvinceMap map;
    const auto initial = map.Load(valid_provinces, valid_adjacency);
    if (!Expect(initial.ok(), "initial valid map should load")) {
        return false;
    }

    const auto rejected = map.Load(invalid_provinces, invalid_adjacency);

    return Expect(!rejected.ok(), "invalid replacement should fail") &&
           Expect(map.province_count() == 2, "old map should remain available") &&
           Expect(map.AreAdjacent(0, 1), "old adjacency should remain intact");
}

[[nodiscard]] bool TestRejectsOutOfRangeNeighbour() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 1, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {4};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == strategos::map::MapValidationCode::kNeighbourIdOutOfRange,
        "out-of-range neighbour should be rejected");
}

[[nodiscard]] bool TestDatasetGeometryAndOwnership() {
    constexpr ProvinceRecord provinces[] = {
        {0, 1, 0, 1, 1, 0},
        {1, 1, 1, 1, 1, 0}
    };
    constexpr ProvinceId adjacency[] = {1, 0};
    constexpr TerrainDefinition terrains[] = {{1, 100, 0, 0, 0x808080FFU}};
    constexpr ProvinceShape shapes[] = {{0, 0, 1, 0}, {1, 1, 1, 0}};
    constexpr PolygonRing rings[] = {{0, 3, 0}, {3, 3, 0}};
    constexpr MapPoint vertices[] = {
        {0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 1.0F},
        {1.0F, 0.0F}, {2.0F, 0.0F}, {2.0F, 1.0F}
    };

    MapDataset dataset;
    const auto result = dataset.Load(
        provinces, adjacency, terrains, shapes, rings, vertices);

    if (!Expect(result.ok(), "valid geometry dataset should load")) return false;
    if (!Expect(dataset.Rings(0).size() == 1, "province zero should have one ring")) return false;
    if (!Expect(dataset.Vertices(dataset.Rings(0)[0]).size() == 3,
                "province zero ring should have three vertices")) return false;
    if (!Expect(dataset.FindTerrain(1) != nullptr, "terrain one should exist")) return false;
    if (!Expect(dataset.province_map().SetOwner(0, 7), "owner update should succeed")) return false;
    if (!Expect(dataset.province_map().FindProvince(0)->owner_id == 7,
                "province owner should update")) return false;
    return Expect(!dataset.province_map().SetOwner(9, 7),
                  "unknown province owner update should fail");
}

[[nodiscard]] bool TestRejectsInvalidGeometry() {
    constexpr ProvinceRecord provinces[] = {{0, 0, 0, 0, 1, 0}};
    constexpr TerrainDefinition terrains[] = {{1, 100, 0, 0, 0x808080FFU}};
    constexpr ProvinceShape shapes[] = {{0, 0, 1, 0}};
    constexpr PolygonRing rings[] = {{0, 2, 0}};
    constexpr MapPoint vertices[] = {{0.0F, 0.0F}, {1.0F, 0.0F}};

    MapDataset dataset;
    const auto result = dataset.Load(
        provinces, std::span<const ProvinceId>{}, terrains, shapes, rings, vertices);
    return Expect(
        result.code == DatasetValidationCode::kRingTooSmall,
        "rings with fewer than three vertices should be rejected");
}


[[nodiscard]] bool TestRejectsRepeatedGeometryVertex() {
    constexpr ProvinceRecord provinces[] = {{0, 0, 0, 0, 1, 0}};
    constexpr TerrainDefinition terrains[] = {{1, 100, 0, 0, 0x808080FFU}};
    constexpr ProvinceShape shapes[] = {{0, 0, 1, 0}};
    constexpr PolygonRing rings[] = {{0, 5, 0}};
    constexpr MapPoint vertices[] = {
        {0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F},
        {0.0F, 1.0F}, {1.0F, 0.0F}
    };
    MapDataset dataset;
    const auto result = dataset.Load(
        provinces, std::span<const ProvinceId>{}, terrains, shapes, rings, vertices);
    return Expect(result.code == DatasetValidationCode::kRepeatedVertex,
                  "binary geometry with a repeated non-closing vertex should be rejected");
}

[[nodiscard]] bool TestOwnershipBorders() {
    constexpr ProvinceRecord provinces[] = {
        {0, 1, 0, 1, 1, 0},
        {1, 1, 1, 2, 1, 0},
        {2, 2, 3, 2, 1, 0},
        {3, 0, 5, 1, 1, 0}
    };
    constexpr ProvinceId adjacency[] = {1, 0, 2, 1, 3, 2};
    ProvinceMap map;
    const auto loaded = map.Load(provinces, adjacency);
    if (!Expect(loaded.ok(), "border test map should load")) return false;

    const auto borders = strategos::map::BuildOwnershipBorders(map);
    if (!Expect(borders.size() == 2, "two ownership borders should be extracted")) return false;
    if (!Expect(borders[0].kind == strategos::map::BorderKind::kInternational,
                "country border should be international")) return false;
    return Expect(borders[1].kind == strategos::map::BorderKind::kUnclaimedFrontier,
                  "unclaimed border should use frontier kind");
}

[[nodiscard]] bool TestConcavePolygonTriangulation() {
    constexpr ProvinceRecord provinces[] = {{0, 1, 0, 0, 1, 0}};
    constexpr TerrainDefinition terrains[] = {{1, 100, 2, 0, 0x6080A0FFU}};
    constexpr ProvinceShape shapes[] = {{0, 0, 1, 0}};
    constexpr PolygonRing rings[] = {{0, 5, 0}};
    constexpr MapPoint vertices[] = {
        {0.0F, 0.0F}, {2.0F, 0.0F}, {2.0F, 2.0F},
        {1.0F, 1.0F}, {0.0F, 2.0F}
    };

    MapDataset dataset;
    const auto loaded = dataset.Load(
        provinces, std::span<const ProvinceId>{}, terrains, shapes, rings, vertices);
    if (!Expect(loaded.ok(), "concave polygon dataset should load")) return false;

    strategos::map::MapRenderMesh mesh;
    const auto built = strategos::map::MapMeshBuilder::Build(dataset, mesh);
    if (!Expect(built.ok(), "concave polygon should triangulate")) return false;
    if (!Expect(mesh.fill_vertices.size() == 5, "mesh should retain five vertices")) return false;
    if (!Expect(mesh.fill_indices.size() == 9, "five-vertex polygon should make three triangles")) return false;
    return Expect(mesh.boundary_indices.size() == 10,
                  "five polygon edges should produce ten boundary indices") &&
           Expect(mesh.fill_vertices[0].y == 0.0F && mesh.fill_vertices[2].y == 2.0F,
                  "mesh construction must preserve geographic northward Y coordinates");
}


[[nodiscard]] bool TestCameraAspectCorrectionAndPanLimits() {
    using strategos::map::ComputeCameraPanLimits;
    using strategos::map::ComputeMapAspectCorrection;
    using strategos::map::CameraPanFractionToClip;

    const auto wide_map = ComputeMapAspectCorrection(2.0F, 1.0F);
    const auto portrait_map = ComputeMapAspectCorrection(2.0F, 0.45F);
    const auto square_limits = ComputeCameraPanLimits(1.0F, 1.0F, 8.0F);
    const auto wide_limits = ComputeCameraPanLimits(2.0F, 1.0F, 8.0F);
    const auto portrait_limits = ComputeCameraPanLimits(2.0F, 0.45F, 8.0F);

    return Expect(wide_map.x == 1.0F && wide_map.y == 0.5F,
                  "2:1 map on 1:1 viewport must letterbox vertically, not squash horizontally") &&
           Expect(portrait_map.x == 1.0F && portrait_map.y == 0.225F,
                  "2:1 map on portrait viewport must retain full horizontal width") &&
           Expect(square_limits.x == 7.0F && square_limits.y == 7.0F,
                  "8x zoom should allow seven clip units of pan on a square map") &&
           Expect(wide_limits.x == 7.0F && wide_limits.y == 3.0F,
                  "2:1 map on 1:1 viewport should have x=7 and y=3 pan limits") &&
           Expect(portrait_limits.x == 7.0F && portrait_limits.y > 0.79F &&
                  portrait_limits.y < 0.81F,
                  "portrait pan limits must follow the corrected aspect ratio") &&
           Expect(CameraPanFractionToClip(1.0F, wide_limits.x) == 7.0F &&
                  CameraPanFractionToClip(1.0F, wide_limits.y) == 3.0F,
                  "normalized pan fraction should reach each computed map edge");
}

[[nodiscard]] bool TestBinaryReaderPreflightsLargeCounts() {
    std::vector<std::byte> header;
    constexpr char magic[] = "STGMAP01";
    for (std::size_t i = 0; i < sizeof(magic) - 1; ++i)
        header.push_back(static_cast<std::byte>(magic[i]));
    AppendU16(header, 1);
    AppendU16(header, 0);
    AppendU32(header, 4000000U);
    AppendU32(header, 4000000U);
    AppendU32(header, 1);
    AppendU32(header, 4000000U);
    AppendU32(header, 4000000U);
    AppendU32(header, 4000000U);
    MapDataset dataset;
    const auto result = MapBinaryReader::Load(header, dataset);
    return Expect(result.code == MapLoadCode::kTruncatedData,
                  "huge counts with no payload must be rejected before allocation");
}


[[nodiscard]] bool TestMoveOwnedLoadsAndMemoryAccounting() {
    std::vector<ProvinceRecord> provinces = {{0, 0, 0, 1, 1, 0}, {1, 0, 1, 1, 1, 0}};
    std::vector<ProvinceId> adjacency = {1, 0};
    ProvinceMap map;
    const auto loaded = map.LoadOwned(std::move(provinces), std::move(adjacency));
    if (!Expect(loaded.ok(), "owned province graph should load")) return false;
    if (!Expect(map.MemoryBytes() >= 2 * sizeof(ProvinceRecord) + 2 * sizeof(ProvinceId),
                "province graph memory accounting should include owned capacities")) return false;
    std::vector<ProvinceRecord> dp = {{0, 0, 0, 1, 1, 0}, {1, 0, 1, 1, 1, 0}};
    std::vector<ProvinceId> da = {1, 0};
    std::vector<TerrainDefinition> terrains = {{1, 100, 0, 0, 0x808080FFU}};
    std::vector<ProvinceShape> shapes = {{0, 0, 1, 0}, {1, 1, 1, 0}};
    std::vector<PolygonRing> rings = {{0, 3, 0}, {3, 3, 0}};
    std::vector<MapPoint> vertices = {{0,0},{1,0},{0,1},{1,0},{2,0},{2,1}};
    MapDataset dataset;
    const auto result = dataset.LoadOwned(std::move(dp), std::move(da),
        std::move(terrains), std::move(shapes), std::move(rings), std::move(vertices));
    return Expect(result.ok(), "owned map dataset should load") &&
           Expect(dataset.MemoryBytes() > map.MemoryBytes(),
                  "dataset memory accounting should include geometry and terrain");
}

[[nodiscard]] bool TestIndexedBoundaryMeshMemory() {
    constexpr ProvinceRecord provinces[] = {{0, 0, 0, 0, 1, 0}};
    constexpr TerrainDefinition terrains[] = {{1, 100, 0, 0, 0x808080FFU}};
    constexpr ProvinceShape shapes[] = {{0, 0, 1, 0}};
    constexpr PolygonRing rings[] = {{0, 4, 0}};
    constexpr MapPoint vertices[] = {{0,0},{1,0},{1,1},{0,1}};
    MapDataset dataset;
    if (!Expect(dataset.Load(provinces, std::span<const ProvinceId>{},
        terrains, shapes, rings, vertices).ok(), "indexed boundary fixture should load")) return false;
    strategos::map::MapRenderMesh mesh;
    if (!Expect(strategos::map::MapMeshBuilder::Build(dataset, mesh).ok(),
        "indexed boundary mesh should build")) return false;
    if (!Expect(mesh.fill_vertices.size() == 4 && mesh.boundary_indices.size() == 8,
        "four-edge polygon should reuse four fill vertices and eight boundary indices")) return false;
    return Expect(mesh.MemoryBytes() < 8 * sizeof(strategos::map::MapRenderVertex) +
        4 * sizeof(strategos::map::MapRenderVertex),
        "indexed boundaries should use less memory than duplicated boundary vertices");
}

[[nodiscard]] bool TestBinaryMapReader() {
    const std::vector<std::byte> bytes = MakeValidMapBytes();
    MapDataset dataset;
    const auto result = MapBinaryReader::Load(bytes, dataset);

    if (!Expect(result.ok(), "valid binary map should load")) return false;
    if (!Expect(dataset.province_map().province_count() == 2,
                "binary map should contain two provinces")) return false;
    if (!Expect(dataset.Rings(1).size() == 1,
                "binary map should load province geometry")) return false;

    const auto truncated = std::span<const std::byte>(bytes).first(bytes.size() - 1);
    const auto rejected = MapBinaryReader::Load(truncated, dataset);
    return Expect(rejected.code == MapLoadCode::kTruncatedData,
                  "truncated binary map should be rejected");
}

}  // namespace

int main() {
    const bool passed =
        TestValidMapLoadsAndQueries() &&
        TestRejectsAsymmetricAdjacency() &&
        TestRejectsUnsortedNeighbours() &&
        TestFailedLoadPreservesExistingMap() &&
        TestRejectsOutOfRangeNeighbour() &&
        TestDatasetGeometryAndOwnership() &&
        TestRejectsInvalidGeometry() &&
        TestRejectsRepeatedGeometryVertex() &&
        TestOwnershipBorders() &&
        TestConcavePolygonTriangulation() &&
        TestCameraAspectCorrectionAndPanLimits() &&
        TestBinaryReaderPreflightsLargeCounts() &&
        TestMoveOwnedLoadsAndMemoryAccounting() &&
        TestIndexedBoundaryMeshMemory() &&
        TestBinaryMapReader();

    if (!passed) {
        return EXIT_FAILURE;
    }

    std::cout << "All Strategos Maximum core tests passed.\n";
    return EXIT_SUCCESS;
}
