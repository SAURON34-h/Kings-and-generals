#pragma once

#include "strategos/map/map_layer_descriptor.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strategos::map {
inline constexpr std::size_t kStgLayerCatalogHeaderBytes = 68;
inline constexpr std::size_t kStgLayerCatalogRecordBytes = 64;
inline constexpr std::size_t kStgLayerCatalogMaximumBytes = 64U * 1024U;
struct StgLayerCatalogEntry final { MapLayerDescriptor descriptor; bool required=false; std::uint32_t dependencies=0; std::string manifest_path; std::array<std::byte,32> content_sha256{}; };
struct StgLayerCatalog final { std::string map_set_id; std::string era_map_id; std::string coordinate_reference_id; std::uint32_t era_map_revision=0; std::uint32_t province_count=0; std::vector<StgLayerCatalogEntry> layers; };
enum class StgLayerCatalogCode : std::uint8_t { kLoaded=0, kInvalidMagic, kUnsupportedVersion, kTruncatedData, kInvalidHeader, kInvalidSectionLayout, kInvalidIdentity, kInvalidLayerRecord, kInvalidPath, kInvalidDigest, kInvalidDependencies, kLayerSetRejected, kOutputTooLarge };
struct StgLayerCatalogResult final { StgLayerCatalogCode code=StgLayerCatalogCode::kLoaded; MapLayerValidationError layer_error=MapLayerValidationError::None; std::uint32_t element_index=0; [[nodiscard]] constexpr bool ok() const noexcept { return code==StgLayerCatalogCode::kLoaded; } };
[[nodiscard]] bool IsSafeLayerRelativePath(std::string_view path) noexcept;

/** Deterministic STGLYR01 v1 serializer. Intended for offline compiler/build tooling. */
class StgLayerCatalogWriter final { public: [[nodiscard]] static StgLayerCatalogResult Write(const StgLayerCatalog&,std::span<const MapLayerDataFormatSupport>,std::vector<std::byte>& destination); };

/** Strict, bounded metadata reader. It never opens layer payload files. */
class StgLayerCatalogReader final { public: [[nodiscard]] static StgLayerCatalogResult Read(std::span<const std::byte>,std::span<const MapLayerDataFormatSupport>,StgLayerCatalog&); };
}  // namespace strategos::map
