#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace strategos::map {

enum class MapLayerKind : std::uint8_t {
    Province = 1,
    Geography = 2,
    Political = 3
};

/**
 * Small catalog descriptor shared by independently stored map layers.
 *
 * This is deliberately separate from STGMAP02's fixed manifest header. Each
 * layer retains its own data format version while sharing immutable era-map
 * identity and coordinate reference metadata.
 */
struct MapLayerDescriptor final {
    MapLayerKind kind = MapLayerKind::Province;
    std::uint16_t descriptor_schema_major = 1;
    std::uint16_t descriptor_schema_minor = 0;
    std::string map_set_id;
    std::string era_map_id;
    std::uint32_t era_map_revision = 0;
    std::string coordinate_reference_id;
    std::uint16_t data_format_major = 0;
    std::uint16_t data_format_minor = 0;
    std::uint32_t province_count = 0;
};

enum class MapLayerValidationError : std::uint8_t {
    None = 0,
    InvalidLayerCount,
    UnsupportedDescriptorSchema,
    InvalidDescriptor,
    UnknownLayerKind,
    DuplicateLayerKind,
    InconsistentMapIdentity,
    MissingProvinceLayer,
    WrongReferenceLayer,
    CrossEraReference,
    ProvinceIdOutOfRange
};

struct MapLayerValidationResult final {
    MapLayerValidationError error = MapLayerValidationError::None;

    [[nodiscard]] bool ok() const noexcept {
        return error == MapLayerValidationError::None;
    }
};

/**
 * Validates one coherent set of independent layer descriptors.
 *
 * Descriptor schema major 1 is supported. Minor revisions are backward
 * compatible and may add only optional fields; a reader must reject a new
 * major revision rather than guessing its meaning. Each layer data-format
 * major is validated by that layer's own reader.
 */
[[nodiscard]] MapLayerValidationResult ValidateMapLayerSet(
    std::span<const MapLayerDescriptor> descriptors) noexcept;

/** Validates map-local province references emitted by a non-province layer. */
[[nodiscard]] MapLayerValidationResult ValidateProvinceReferences(
    const MapLayerDescriptor& province_layer,
    std::string_view referenced_era_map_id,
    std::span<const std::uint32_t> province_ids) noexcept;

}  // namespace strategos::map
