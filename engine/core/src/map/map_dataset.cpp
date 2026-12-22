#include "strategos/map/map_dataset.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace strategos::map {

DatasetValidationResult MapDataset::Load(
    const std::span<const ProvinceRecord> provinces,
    const std::span<const ProvinceId> adjacency,
    const std::span<const TerrainDefinition> terrains,
    const std::span<const ProvinceShape> shapes,
    const std::span<const PolygonRing> rings,
    const std::span<const MapPoint> vertices) {
    return LoadOwned(
        std::vector<ProvinceRecord>(provinces.begin(), provinces.end()),
        std::vector<ProvinceId>(adjacency.begin(), adjacency.end()),
        std::vector<TerrainDefinition>(terrains.begin(), terrains.end()),
        std::vector<ProvinceShape>(shapes.begin(), shapes.end()),
        std::vector<PolygonRing>(rings.begin(), rings.end()),
        std::vector<MapPoint>(vertices.begin(), vertices.end()));
}

DatasetValidationResult MapDataset::LoadOwned(
    std::vector<ProvinceRecord> provinces,
    std::vector<ProvinceId> adjacency,
    std::vector<TerrainDefinition> terrains,
    std::vector<ProvinceShape> shapes,
    std::vector<PolygonRing> rings,
    std::vector<MapPoint> vertices) {
    if (shapes.size() != provinces.size()) {
        return {DatasetValidationCode::kShapeCountMismatch, 0, 0};
    }

    if (terrains.empty()) {
        return {DatasetValidationCode::kMissingTerrain, 0, 0};
    }

    const MapValidationResult map_validation =
        ProvinceMap::Validate(provinces, adjacency);
    if (!map_validation.ok()) {
        return {DatasetValidationCode::kInvalidProvinceGraph,
                map_validation.province_id, map_validation.related_id};
    }

    for (std::size_t i = 0; i < terrains.size(); ++i) {
        if (i > 0 && terrains[i - 1].id >= terrains[i].id) {
            return {DatasetValidationCode::kTerrainIdNotUnique, 0,
                    static_cast<std::uint32_t>(i)};
        }
    }

    for (std::size_t i = 0; i < provinces.size(); ++i) {
        const ProvinceRecord& province = provinces[i];
        const auto terrain_iterator = std::lower_bound(
            terrains.begin(), terrains.end(), province.terrain_id,
            [](const TerrainDefinition& terrain, const TerrainId id) {
                return terrain.id < id;
            });
        if (terrain_iterator == terrains.end() ||
            terrain_iterator->id != province.terrain_id) {
            return {DatasetValidationCode::kMissingTerrain, province.id,
                    static_cast<std::uint32_t>(i)};
        }

        const ProvinceShape& shape = shapes[i];
        if (shape.province_id != province.id) {
            return {DatasetValidationCode::kShapeIdMismatch, province.id,
                    static_cast<std::uint32_t>(i)};
        }

        const std::size_t ring_offset = shape.ring_offset;
        const std::size_t ring_count = shape.ring_count;
        if (ring_offset > rings.size() ||
            ring_count > rings.size() - ring_offset) {
            return {DatasetValidationCode::kRingRangeOutOfBounds, province.id,
                    static_cast<std::uint32_t>(i)};
        }

        for (std::size_t ring_index = ring_offset;
             ring_index < ring_offset + ring_count; ++ring_index) {
            const PolygonRing& ring = rings[ring_index];
            if (ring.vertex_count < 3) {
                return {DatasetValidationCode::kRingTooSmall, province.id,
                        static_cast<std::uint32_t>(ring_index)};
            }

            const std::size_t vertex_offset = ring.vertex_offset;
            const std::size_t vertex_count = ring.vertex_count;
            if (vertex_offset > vertices.size() ||
                vertex_count > vertices.size() - vertex_offset) {
                return {DatasetValidationCode::kVertexRangeOutOfBounds,
                        province.id, static_cast<std::uint32_t>(ring_index)};
            }

            for (std::size_t vertex_index = vertex_offset;
                 vertex_index < vertex_offset + vertex_count; ++vertex_index) {
                const MapPoint& point = vertices[vertex_index];
                if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
                    return {DatasetValidationCode::kNonFiniteCoordinate,
                            province.id, static_cast<std::uint32_t>(vertex_index)};
                }
            }
        }
    }

    ProvinceMap new_map;
    const MapValidationResult map_result = new_map.LoadOwned(
        std::move(provinces), std::move(adjacency));
    if (!map_result.ok()) {
        return {DatasetValidationCode::kInvalidProvinceGraph,
                map_result.province_id, map_result.related_id};
    }

    province_map_ = std::move(new_map);
    terrains_.swap(terrains);
    shapes_.swap(shapes);
    rings_.swap(rings);
    vertices_.swap(vertices);
    return {};
}

void MapDataset::Clear() noexcept {
    province_map_.Clear();
    terrains_.clear();
    shapes_.clear();
    rings_.clear();
    vertices_.clear();
}

std::size_t MapDataset::MemoryBytes() const noexcept {
    return province_map_.MemoryBytes() +
           terrains_.capacity() * sizeof(TerrainDefinition) +
           shapes_.capacity() * sizeof(ProvinceShape) +
           rings_.capacity() * sizeof(PolygonRing) +
           vertices_.capacity() * sizeof(MapPoint);
}

const ProvinceMap& MapDataset::province_map() const noexcept {
    return province_map_;
}

ProvinceMap& MapDataset::province_map() noexcept {
    return province_map_;
}

std::span<const TerrainDefinition> MapDataset::terrains() const noexcept {
    return terrains_;
}

const TerrainDefinition* MapDataset::FindTerrain(const TerrainId id) const noexcept {
    const auto iterator = std::lower_bound(
        terrains_.begin(), terrains_.end(), id,
        [](const TerrainDefinition& terrain, const TerrainId value) {
            return terrain.id < value;
        });
    return iterator != terrains_.end() && iterator->id == id
        ? &*iterator
        : nullptr;
}

const ProvinceShape* MapDataset::FindShape(const ProvinceId id) const noexcept {
    if (id >= shapes_.size()) {
        return nullptr;
    }
    return &shapes_[id];
}

std::span<const PolygonRing> MapDataset::Rings(
    const ProvinceId id) const noexcept {
    const ProvinceShape* shape = FindShape(id);
    if (shape == nullptr || shape->ring_count == 0) {
        return {};
    }
    return std::span<const PolygonRing>(
        rings_.data() + shape->ring_offset, shape->ring_count);
}

std::span<const MapPoint> MapDataset::Vertices(
    const PolygonRing& ring) const noexcept {
    if (ring.vertex_count == 0 ||
        ring.vertex_offset > vertices_.size() ||
        ring.vertex_count > vertices_.size() - ring.vertex_offset) {
        return {};
    }
    return std::span<const MapPoint>(
        vertices_.data() + ring.vertex_offset, ring.vertex_count);
}

}  // namespace strategos::map
