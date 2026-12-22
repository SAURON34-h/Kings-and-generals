#pragma once

#include "strategos/map/map_dataset.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace strategos::map {

struct MapRenderVertex final {
    float x = 0.0F;
    float y = 0.0F;
    float elevation = 0.0F;
    float red = 0.5F;
    float green = 0.5F;
    float blue = 0.5F;
    float alpha = 1.0F;
};

struct MapRenderMesh final {
    std::vector<MapRenderVertex> fill_vertices;
    std::vector<std::uint32_t> fill_indices;
    std::vector<std::uint32_t> boundary_indices;

    [[nodiscard]] std::size_t MemoryBytes() const noexcept {
        return fill_vertices.capacity() * sizeof(MapRenderVertex) +
               fill_indices.capacity() * sizeof(std::uint32_t) +
               boundary_indices.capacity() * sizeof(std::uint32_t);
    }
};

enum class MeshBuildCode : std::uint8_t {
    kBuilt = 0,
    kTriangulationFailed,
    kIndexLimitExceeded
};

struct MeshBuildResult final {
    MeshBuildCode code = MeshBuildCode::kBuilt;
    ProvinceId province_id = 0;

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == MeshBuildCode::kBuilt;
    }
};

/**
 * Converts validated polygon rings into indexed triangles using ear clipping.
 * Each ring is treated as an independent filled polygon in this version.
 */
class MapMeshBuilder final {
public:
    [[nodiscard]] static MeshBuildResult Build(
        const MapDataset& dataset,
        MapRenderMesh& destination);
};

}  // namespace strategos::map
