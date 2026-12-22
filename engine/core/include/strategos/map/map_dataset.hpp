#pragma once

#include "strategos/map/province_map.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace strategos::map {

struct MapPoint final {
    float x = 0.0F;
    float y = 0.0F;
};

struct TerrainDefinition final {
    TerrainId id = 0;
    std::uint16_t movement_cost = 100;
    std::int16_t elevation = 0;
    std::uint16_t flags = 0;
    std::uint32_t rgba = 0x808080FFU;
};

struct ProvinceShape final {
    ProvinceId province_id = 0;
    std::uint32_t ring_offset = 0;
    std::uint16_t ring_count = 0;
    std::uint16_t flags = 0;
};

struct PolygonRing final {
    std::uint32_t vertex_offset = 0;
    std::uint32_t vertex_count = 0;
    std::uint32_t flags = 0;
};

enum class DatasetValidationCode : std::uint8_t {
    kValid = 0,
    kShapeCountMismatch,
    kShapeIdMismatch,
    kRingRangeOutOfBounds,
    kRingTooSmall,
    kVertexRangeOutOfBounds,
    kNonFiniteCoordinate,
    kMissingTerrain,
    kTerrainIdNotUnique,
    kInvalidProvinceGraph
};

struct DatasetValidationResult final {
    DatasetValidationCode code = DatasetValidationCode::kValid;
    ProvinceId province_id = 0;
    std::uint32_t element_index = 0;

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == DatasetValidationCode::kValid;
    }
};

/**
 * Immutable map geometry and terrain metadata paired with the province graph.
 * Ownership remains mutable through SetOwner and is independent of geometry.
 */
class MapDataset final {
public:
    [[nodiscard]] DatasetValidationResult Load(
        std::span<const ProvinceRecord> provinces,
        std::span<const ProvinceId> adjacency,
        std::span<const TerrainDefinition> terrains,
        std::span<const ProvinceShape> shapes,
        std::span<const PolygonRing> rings,
        std::span<const MapPoint> vertices);
    [[nodiscard]] DatasetValidationResult LoadOwned(
        std::vector<ProvinceRecord> provinces,
        std::vector<ProvinceId> adjacency,
        std::vector<TerrainDefinition> terrains,
        std::vector<ProvinceShape> shapes,
        std::vector<PolygonRing> rings,
        std::vector<MapPoint> vertices);

    void Clear() noexcept;
    [[nodiscard]] std::size_t MemoryBytes() const noexcept;

    [[nodiscard]] const ProvinceMap& province_map() const noexcept;
    [[nodiscard]] ProvinceMap& province_map() noexcept;

    [[nodiscard]] std::span<const TerrainDefinition> terrains() const noexcept;
    [[nodiscard]] const TerrainDefinition* FindTerrain(TerrainId id) const noexcept;
    [[nodiscard]] const ProvinceShape* FindShape(ProvinceId id) const noexcept;
    [[nodiscard]] std::span<const PolygonRing> Rings(ProvinceId id) const noexcept;
    [[nodiscard]] std::span<const MapPoint> Vertices(
        const PolygonRing& ring) const noexcept;

private:
    ProvinceMap province_map_;
    std::vector<TerrainDefinition> terrains_;
    std::vector<ProvinceShape> shapes_;
    std::vector<PolygonRing> rings_;
    std::vector<MapPoint> vertices_;
};

}  // namespace strategos::map
