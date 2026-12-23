#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace strategos::map {

enum class MapLayerId : std::uint8_t {
    kProvince = 1,
    kTopology = 2,
    kElevation = 3,
    kTerrain = 4,
    kPolitical = 5
};

struct SchemaVersion final {
    std::uint16_t major = 1;
    std::uint16_t minor = 0;
    std::uint16_t patch = 0;
};

struct LayerMemoryBudget final {
    std::uint64_t cpu_bytes = 0;
    std::uint64_t gpu_bytes = 0;
    std::uint64_t staging_bytes = 0;
};

struct MapLayerDescriptor final {
    MapLayerId id = MapLayerId::kProvince;
    SchemaVersion version{};
    bool required = true;
    std::uint64_t feature_flags = 0;
    std::uint64_t required_feature_flags = 0;
    std::string_view manifest_path;
    LayerMemoryBudget budget{};
};

struct MapDescriptor final {
    std::string_view era_map_id;
    std::string_view revision;
    std::string_view coordinate_reference;
    std::uint32_t province_count = 0;
    std::span<const MapLayerDescriptor> layers;
};

struct LayerCompatibility final {
    MapLayerId id = MapLayerId::kProvince;
    std::uint16_t minimum_major = 1;
    std::uint16_t maximum_major = 1;
    std::uint64_t supported_features = 0;
    LayerMemoryBudget maximum_budget{};
};

struct MapDescriptorLimits final {
    std::uint64_t total_cpu_bytes = 0;
    std::uint64_t total_gpu_bytes = 0;
    std::uint64_t total_staging_bytes = 0;
};

enum class MapDescriptorCode : std::uint8_t {
    kValid = 0,
    kMissingIdentity,
    kInvalidProvinceCount,
    kUnknownLayer,
    kDuplicateLayer,
    kMissingProvinceLayer,
    kInvalidManifestPath,
    kDuplicateManifestPath,
    kUnsupportedMajorVersion,
    kInvalidFeatureFlags,
    kUnsupportedRequiredFeature,
    kLayerBudgetExceeded,
    kTotalBudgetExceeded
};

struct MapDescriptorResult final {
    MapDescriptorCode code = MapDescriptorCode::kValid;
    MapLayerId layer = MapLayerId::kProvince;
    std::uint32_t index = 0;
    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == MapDescriptorCode::kValid;
    }
};

enum class MapReferenceCode : std::uint8_t {
    kValid = 0,
    kWrongEraMap,
    kWrongRevision,
    kProvinceOutOfRange
};

struct MapReferenceResult final {
    MapReferenceCode code = MapReferenceCode::kValid;
    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == MapReferenceCode::kValid;
    }
};

/** Validates an in-memory shared map descriptor before any layer payload is opened. */
[[nodiscard]] MapDescriptorResult ValidateMapDescriptor(
    const MapDescriptor& descriptor,
    std::span<const LayerCompatibility> compatibility,
    const MapDescriptorLimits& limits) noexcept;

/** Validates a province reference against an exact immutable map identity/revision. */
[[nodiscard]] MapReferenceResult ValidateProvinceReference(
    std::string_view reference_map_id,
    std::string_view reference_revision,
    std::uint32_t province_id,
    const MapDescriptor& target) noexcept;

}  // namespace strategos::map
