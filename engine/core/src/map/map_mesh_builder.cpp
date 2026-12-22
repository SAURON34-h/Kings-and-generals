#include "strategos/map/map_mesh_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace strategos::map {
namespace {

constexpr float kEpsilon = 1.0e-6F;

[[nodiscard]] float Cross(
    const MapPoint& a,
    const MapPoint& b,
    const MapPoint& c) noexcept {
    return (b.x - a.x) * (c.y - a.y) -
           (b.y - a.y) * (c.x - a.x);
}

[[nodiscard]] float SignedArea(const std::span<const MapPoint> points) noexcept {
    float area = 0.0F;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const MapPoint& current = points[i];
        const MapPoint& next = points[(i + 1) % points.size()];
        area += current.x * next.y - next.x * current.y;
    }
    return area * 0.5F;
}

[[nodiscard]] bool PointInTriangle(
    const MapPoint& point,
    const MapPoint& a,
    const MapPoint& b,
    const MapPoint& c,
    const float orientation) noexcept {
    const float ab = Cross(a, b, point) * orientation;
    const float bc = Cross(b, c, point) * orientation;
    const float ca = Cross(c, a, point) * orientation;
    return ab >= -kEpsilon && bc >= -kEpsilon && ca >= -kEpsilon;
}

[[nodiscard]] MapRenderVertex MakeVertex(
    const MapPoint& point,
    const TerrainDefinition& terrain) noexcept {
    constexpr float kByteScale = 1.0F / 255.0F;
    return {
        point.x,
        point.y,
        static_cast<float>(terrain.elevation),
        static_cast<float>((terrain.rgba >> 24U) & 0xFFU) * kByteScale,
        static_cast<float>((terrain.rgba >> 16U) & 0xFFU) * kByteScale,
        static_cast<float>((terrain.rgba >> 8U) & 0xFFU) * kByteScale,
        static_cast<float>(terrain.rgba & 0xFFU) * kByteScale
    };
}

[[nodiscard]] bool TriangulateRing(
    const std::span<const MapPoint> points,
    const std::uint32_t base_index,
    std::vector<std::uint32_t>& indices) {
    if (points.size() < 3 ||
        points.size() > std::numeric_limits<std::uint32_t>::max() - base_index) {
        return false;
    }

    const float area = SignedArea(points);
    if (std::abs(area) <= kEpsilon) {
        return false;
    }
    const float orientation = area > 0.0F ? 1.0F : -1.0F;

    std::vector<std::uint32_t> polygon(points.size());
    std::iota(polygon.begin(), polygon.end(), 0U);

    std::size_t remaining = polygon.size();
    while (remaining > 3) {
        bool ear_found = false;

        for (std::size_t i = 0; i < remaining; ++i) {
            const std::uint32_t previous = polygon[(i + remaining - 1) % remaining];
            const std::uint32_t current = polygon[i];
            const std::uint32_t next = polygon[(i + 1) % remaining];

            const MapPoint& a = points[previous];
            const MapPoint& b = points[current];
            const MapPoint& c = points[next];

            if (Cross(a, b, c) * orientation <= kEpsilon) {
                continue;
            }

            bool contains_vertex = false;
            for (std::size_t j = 0; j < remaining; ++j) {
                const std::uint32_t candidate = polygon[j];
                if (candidate == previous || candidate == current ||
                    candidate == next) {
                    continue;
                }
                if (PointInTriangle(points[candidate], a, b, c, orientation)) {
                    contains_vertex = true;
                    break;
                }
            }

            if (contains_vertex) {
                continue;
            }

            indices.push_back(base_index + previous);
            indices.push_back(base_index + current);
            indices.push_back(base_index + next);
            polygon.erase(polygon.begin() + static_cast<std::ptrdiff_t>(i));
            --remaining;
            ear_found = true;
            break;
        }

        if (!ear_found) {
            return false;
        }
    }

    indices.push_back(base_index + polygon[0]);
    indices.push_back(base_index + polygon[1]);
    indices.push_back(base_index + polygon[2]);
    return true;
}

}  // namespace

MeshBuildResult MapMeshBuilder::Build(
    const MapDataset& dataset,
    MapRenderMesh& destination) {
    MapRenderMesh mesh;

    for (std::size_t province_index = 0;
         province_index < dataset.province_map().province_count();
         ++province_index) {
        const auto province_id = static_cast<ProvinceId>(province_index);
        const auto* province = dataset.province_map().FindProvince(province_id);
        if (province == nullptr) {
            continue;
        }

        const TerrainDefinition* terrain = dataset.FindTerrain(province->terrain_id);
        if (terrain == nullptr) {
            return {MeshBuildCode::kTriangulationFailed, province_id};
        }

        for (const PolygonRing& ring : dataset.Rings(province_id)) {
            const std::span<const MapPoint> points = dataset.Vertices(ring);
            constexpr std::size_t kMaxVertexCount =
                std::numeric_limits<std::uint32_t>::max();
            if (points.size() < 3 || points.size() > kMaxVertexCount ||
                mesh.fill_vertices.size() > kMaxVertexCount - points.size()) {
                return {MeshBuildCode::kIndexLimitExceeded, province_id};
            }

            const auto base_index =
                static_cast<std::uint32_t>(mesh.fill_vertices.size());
            for (const MapPoint& point : points) {
                mesh.fill_vertices.push_back(MakeVertex(point, *terrain));
            }

            if (!TriangulateRing(points, base_index, mesh.fill_indices)) {
                return {MeshBuildCode::kTriangulationFailed, province_id};
            }

            for (std::size_t i = 0; i < points.size(); ++i) {
                const auto first = static_cast<std::uint32_t>(i);
                const auto second = static_cast<std::uint32_t>(
                    (i + 1) % points.size());
                mesh.boundary_indices.push_back(base_index + first);
                mesh.boundary_indices.push_back(base_index + second);
            }
        }
    }

    destination = std::move(mesh);
    return {};
}

}  // namespace strategos::map
