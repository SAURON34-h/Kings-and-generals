#pragma once

#include <algorithm>
#include <cmath>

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

struct MapWorldBounds final {
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
};

/**
 * Inverts the renderer's aspect correction, zoom and normalized pan to obtain
 * the map-space rectangle visible through the current viewport. Bounds are
 * intentionally not clipped to the map; the chunk selector clips them.
 */
[[nodiscard]] inline bool ComputeCameraVisibleBounds(
    const double world_min_x, const double world_min_y,
    const double world_max_x, const double world_max_y,
    const float viewport_aspect, const float zoom,
    const float pan_fraction_x, const float pan_fraction_y,
    MapWorldBounds& destination) noexcept {
    if (!std::isfinite(world_min_x) || !std::isfinite(world_min_y) ||
        !std::isfinite(world_max_x) || !std::isfinite(world_max_y) ||
        !(world_max_x > world_min_x) || !(world_max_y > world_min_y) ||
        !std::isfinite(viewport_aspect) || !(viewport_aspect > 0.0F) ||
        !std::isfinite(zoom) || !(zoom > 0.0F) ||
        !std::isfinite(pan_fraction_x) || !std::isfinite(pan_fraction_y)) {
        return false;
    }
    const double width = world_max_x - world_min_x;
    const double height = world_max_y - world_min_y;
    const float map_aspect = static_cast<float>(width / height);
    if (!std::isfinite(map_aspect) || !(map_aspect > 0.0F)) return false;

    const auto correction = ComputeMapAspectCorrection(map_aspect, viewport_aspect);
    const float safe_zoom = std::clamp(zoom, 1.0F, kMaximumCameraZoom);
    const auto limits = ComputeCameraPanLimits(map_aspect, viewport_aspect, safe_zoom);
    const float pan_x = CameraPanFractionToClip(pan_fraction_x, limits.x);
    const float pan_y = CameraPanFractionToClip(pan_fraction_y, limits.y);
    const auto normalized_x = [safe_zoom, pan_x, correction](const float clip) {
        return ((clip - pan_x) / (safe_zoom * correction.x) + 1.0F) * 0.5F;
    };
    const auto normalized_y = [safe_zoom, pan_y, correction](const float clip) {
        return ((clip - pan_y) / (safe_zoom * correction.y) + 1.0F) * 0.5F;
    };
    const MapWorldBounds visible{
        world_min_x + normalized_x(-1.0F) * width,
        world_min_y + normalized_y(-1.0F) * height,
        world_min_x + normalized_x(1.0F) * width,
        world_min_y + normalized_y(1.0F) * height
    };
    if (!std::isfinite(visible.min_x) || !std::isfinite(visible.min_y) ||
        !std::isfinite(visible.max_x) || !std::isfinite(visible.max_y) ||
        !(visible.max_x > visible.min_x) || !(visible.max_y > visible.min_y)) {
        return false;
    }
    destination = visible;
    return true;
}

}  // namespace strategos::map
