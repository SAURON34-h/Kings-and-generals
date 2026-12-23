#include "strategos/map/map_layer_descriptor.hpp"

namespace strategos::map {
namespace {

[[nodiscard]] bool IsKnownLayerKind(const MapLayerKind kind) noexcept {
    switch (kind) {
        case MapLayerKind::Province:
        case MapLayerKind::Geography:
        case MapLayerKind::Political:
            return true;
    }
    return false;
}

}  // namespace

MapLayerValidationResult ValidateMapLayerSet(
    const std::span<const MapLayerDescriptor> descriptors) noexcept {
    if (descriptors.empty() || descriptors.size() > 3U) {
        return {MapLayerValidationError::InvalidLayerCount};
    }

    const auto& identity = descriptors.front();
    bool seen_province = false;
    bool seen_geography = false;
    bool seen_political = false;

    for (const auto& descriptor : descriptors) {
        if (descriptor.descriptor_schema_major != 1U) {
            return {MapLayerValidationError::UnsupportedDescriptorSchema};
        }
        if (descriptor.map_set_id.empty() || descriptor.era_map_id.empty() ||
            descriptor.coordinate_reference_id.empty() ||
            descriptor.era_map_revision == 0U || descriptor.province_count == 0U ||
            descriptor.data_format_major == 0U) {
            return {MapLayerValidationError::InvalidDescriptor};
        }
        if (!IsKnownLayerKind(descriptor.kind)) {
            return {MapLayerValidationError::UnknownLayerKind};
        }

        bool* seen = nullptr;
        switch (descriptor.kind) {
            case MapLayerKind::Province:
                seen = &seen_province;
                break;
            case MapLayerKind::Geography:
                seen = &seen_geography;
                break;
            case MapLayerKind::Political:
                seen = &seen_political;
                break;
        }
        if (*seen) return {MapLayerValidationError::DuplicateLayerKind};
        *seen = true;

        if (descriptor.map_set_id != identity.map_set_id ||
            descriptor.era_map_id != identity.era_map_id ||
            descriptor.era_map_revision != identity.era_map_revision ||
            descriptor.coordinate_reference_id != identity.coordinate_reference_id ||
            descriptor.province_count != identity.province_count) {
            return {MapLayerValidationError::InconsistentMapIdentity};
        }
    }

    if (!seen_province) return {MapLayerValidationError::MissingProvinceLayer};
    return {};
}

MapLayerValidationResult ValidateProvinceReferences(
    const MapLayerDescriptor& province_layer,
    const std::string_view referenced_era_map_id,
    const std::span<const std::uint32_t> province_ids) noexcept {
    if (province_layer.kind != MapLayerKind::Province) {
        return {MapLayerValidationError::WrongReferenceLayer};
    }
    if (province_layer.era_map_id.empty() || province_layer.province_count == 0U) {
        return {MapLayerValidationError::InvalidDescriptor};
    }
    if (referenced_era_map_id != province_layer.era_map_id) {
        return {MapLayerValidationError::CrossEraReference};
    }
    for (const auto province_id : province_ids) {
        if (province_id >= province_layer.province_count) {
            return {MapLayerValidationError::ProvinceIdOutOfRange};
        }
    }
    return {};
}

}  // namespace strategos::map
