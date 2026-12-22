#pragma once

#include "strategos/map/map_dataset.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace strategos::map {

/**
 * Uniform-grid broad phase plus exact point-in-ring tests for province picking.
 * Coordinates are map-space coordinates, before camera/aspect transforms.
 */
class ProvinceHitTester final {
public:
    [[nodiscard]] bool Build(const MapDataset& dataset);
    [[nodiscard]] bool HitTest(
        const MapDataset& dataset, float map_x, float map_y,
        ProvinceId& province_id) const noexcept;

    [[nodiscard]] std::size_t MemoryBytes() const noexcept;

private:
    static constexpr std::size_t kGridWidth = 64;
    static constexpr std::size_t kGridHeight = 32;

    float min_x_ = 0.0F;
    float min_y_ = 0.0F;
    float size_x_ = 1.0F;
    float size_y_ = 1.0F;
    std::vector<std::vector<ProvinceId>> cells_;
};

}  // namespace strategos::map
