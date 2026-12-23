#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
namespace strategos::map {
enum class MapLayerKind : std::uint8_t { Province=1, Elevation=2, Terrain=3, Hydrography=4, Political=5 };
inline constexpr std::size_t kMapLayerCount=5;
struct MapLayerDescriptor final {
 MapLayerKind kind=MapLayerKind::Province; std::uint16_t descriptor_schema_major=1, descriptor_schema_minor=0;
 std::string map_set_id, era_map_id; std::uint32_t era_map_revision=0; std::string coordinate_reference_id;
 std::uint16_t data_format_major=0, data_format_minor=0; std::uint32_t province_count=0;
};
struct MapLayerDataFormatSupport final {
 MapLayerKind kind=MapLayerKind::Province;
 std::uint16_t major=1;
 std::uint16_t maximum_minor=0;
};
enum class MapLayerValidationError : std::uint8_t { None=0, InvalidLayerCount, UnsupportedDescriptorSchema, InvalidDescriptor, UnknownLayerKind, DuplicateLayerKind, InconsistentMapIdentity, MissingProvinceLayer, MissingDataFormatSupport, DuplicateDataFormatSupport, InvalidDataFormatSupport, UnsupportedDataFormatVersion, WrongReferenceLayer, CrossEraReference, ProvinceIdOutOfRange };
struct MapLayerValidationResult final { MapLayerValidationError error=MapLayerValidationError::None; [[nodiscard]] bool ok() const noexcept { return error==MapLayerValidationError::None; } };
[[nodiscard]] MapLayerValidationResult ValidateMapLayerSet(std::span<const MapLayerDescriptor>,std::span<const MapLayerDataFormatSupport>) noexcept;
[[nodiscard]] MapLayerValidationResult ValidateProvinceReferences(const MapLayerDescriptor&,std::string_view,std::span<const std::uint32_t>) noexcept;
}
