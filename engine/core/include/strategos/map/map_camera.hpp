#pragma once

#include <algorithm>

namespace strategos::map {

inline constexpr float kMaximumCameraZoom = 32.0F;

struct MapAspectCorrection final {
    float x = 1.0F;
    float y = 1.0F;
};

struct CameraPanLimits final {
    float x = 0.0F;
    float y = 0.0F;
};

/** Fits the map without distorting it, letterboxing the longer map axis. */
[[nodiscard]] inline MapAspectCorrection ComputeMapAspectCorrection(
    const float map_aspect,
    const float viewport_aspect) noexcept {
    if (!(map_aspect > 0.0F) || !(viewport_aspect > 0.0F)) return {};
    return {
        std::min(1.0F, map_aspect / viewport_aspect),
        std::min(1.0F, viewport_aspect / map_aspect)
    };
}

/** Returns the maximum clip-space translation that keeps the map edge reachable. */
[[nodiscard]] inline CameraPanLimits ComputeCameraPanLimits(
    const float map_aspect,
    const float viewport_aspect,
    const float zoom) noexcept {
    const auto correction = ComputeMapAspectCorrection(map_aspect, viewport_aspect);
    if (!(map_aspect > 0.0F) || !(viewport_aspect > 0.0F)) return {};
    const float safe_zoom = std::clamp(zoom, 1.0F, kMaximumCameraZoom);
    return {
        std::max(0.0F, correction.x * safe_zoom - 1.0F),
        std::max(0.0F, correction.y * safe_zoom - 1.0F)
    };
}

/** Kotlin and C++ exchange pan as a normalized fraction of the available travel. */
[[nodiscard]] inline float CameraPanFractionToClip(
    const float fraction,
    const float limit) noexcept {
    return std::clamp(fraction, -1.0F, 1.0F) * limit;
}

}  // namespace strategos::map
