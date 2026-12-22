#pragma once
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/map_camera.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
namespace strategos::map {
class StgMap02ChunkSelector final {
public:
    [[nodiscard]] bool Build(const StgMap02Manifest& manifest);
    [[nodiscard]] bool SelectVisibleChunks(const MapWorldBounds& camera_bounds,
        std::uint8_t lod, std::vector<std::uint32_t>& destination,
        bool include_safety_margin = true) const;
    [[nodiscard]] std::size_t MemoryBytes() const noexcept;
    [[nodiscard]] bool ready() const noexcept { return ready_; }
private:
    struct LodIndex final {
        std::unordered_map<std::uint64_t, std::uint32_t> by_grid;
        double cell_width = 0.0;
        double cell_height = 0.0;
        std::int32_t min_grid_x = 0, min_grid_y = 0;
        std::int32_t max_grid_x = -1, max_grid_y = -1;
        bool populated = false;
    };
    [[nodiscard]] static std::uint64_t GridKey(
        std::int32_t grid_x, std::int32_t grid_y) noexcept;
    std::array<LodIndex, 3> levels_;
    double world_min_x_ = 0.0, world_min_y_ = 0.0;
    double world_max_x_ = 0.0, world_max_y_ = 0.0;
    bool ready_ = false;
};
}  // namespace strategos::map
