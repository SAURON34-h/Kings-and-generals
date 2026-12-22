#pragma once

#include <algorithm>

namespace strategos::map {

inline constexpr float kMaximumCameraZoom = 8.0F;

struct CameraPanLimits final {
    float x = 0.0F;
    float y = 0.0F;
};

/** Returns the maximum clip-space translation that keeps the map edge reachable. */
[[nodiscard]] inline CameraPanLimits ComputeCameraPanLimits(
    const float map_aspect,
    const float viewport_aspect,
    const float zoom) noexcept {
    if (!(map_aspect > 0.0F) || !(viewport_aspect > 0.0F)) return {};
    const float safe_zoom = std::clamp(zoom, 1.0F, kMaximumCameraZoom);
    const float correction_x = std::min(1.0F, viewport_aspect / map_aspect);
    const float correction_y = std::min(1.0F, map_aspect / viewport_aspect);
    return {
        std::max(0.0F, correction_x * safe_zoom - 1.0F),
        std::max(0.0F, correction_y * safe_zoom - 1.0F)
    };
}

/** GeoJSON latitude-normalized Y grows northward; OpenGL clip-space Y grows upward. */
[[nodiscard]] constexpr float MapNormalizedYToClipY(
    const float normalized_y) noexcept {
    return normalized_y * 2.0F - 1.0F;
}

/** Kotlin and C++ exchange pan as a normalized fraction of the available travel. */
[[nodiscard]] inline float CameraPanFractionToClip(
    const float fraction,
    const float limit) noexcept {
    return std::clamp(fraction, -1.0F, 1.0F) * limit;
}

}  // namespace strategos::map
