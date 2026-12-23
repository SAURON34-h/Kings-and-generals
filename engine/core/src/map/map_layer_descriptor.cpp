#include "strategos/map/map_layer_descriptor.hpp"

#include <array>

namespace strategos::map {
namespace {
bool Known(const MapLayerKind kind) noexcept {
    switch (kind) {
        case MapLayerKind::Province:
        case MapLayerKind::Elevation:
        case MapLayerKind::Terrain:
        case MapLayerKind::Hydrography:
        case MapLayerKind::Political: return true;
    }
    return false;
}
std::size_t Index(const MapLayerKind kind) noexcept { return static_cast<std::size_t>(kind) - 1U; }
const MapLayerDataFormatSupport* FindSupport(const MapLayerKind kind, const std::span<const MapLayerDataFormatSupport> supports) noexcept {
    for (const auto& support : supports) if (support.kind == kind) return &support;
    return nullptr;
}
}  // namespace
MapLayerValidationResult ValidateMapLayerSet(const std::span<const MapLayerDescriptor> descriptors, const std::span<const MapLayerDataFormatSupport> supported_formats) noexcept {
    if (descriptors.empty() || descriptors.size() > kMapLayerCount) return {MapLayerValidationError::InvalidLayerCount};
    std::array<bool, kMapLayerCount> support_seen{};
    for (const auto& support : supported_formats) {
        if (!Known(support.kind)) return {MapLayerValidationError::UnknownLayerKind};
        const auto index = Index(support.kind);
        if (support_seen[index]) return {MapLayerValidationError::DuplicateDataFormatSupport};
        support_seen[index] = true;
        if (support.major == 0U) return {MapLayerValidationError::InvalidDataFormatSupport};
    }
    const auto& identity = descriptors.front();
    std::array<bool, kMapLayerCount> layer_seen{};
    for (const auto& descriptor : descriptors) {
        if (descriptor.descriptor_schema_major != 1U) return {MapLayerValidationError::UnsupportedDescriptorSchema};
        if (descriptor.map_set_id.empty() || descriptor.era_map_id.empty() || descriptor.coordinate_reference_id.empty() || descriptor.era_map_revision == 0U || descriptor.province_count == 0U || descriptor.data_format_major == 0U) return {MapLayerValidationError::InvalidDescriptor};
        if (!Known(descriptor.kind)) return {MapLayerValidationError::UnknownLayerKind};
        const auto index = Index(descriptor.kind);
        if (layer_seen[index]) return {MapLayerValidationError::DuplicateLayerKind};
        layer_seen[index] = true;
        if (descriptor.map_set_id != identity.map_set_id || descriptor.era_map_id != identity.era_map_id || descriptor.era_map_revision != identity.era_map_revision || descriptor.coordinate_reference_id != identity.coordinate_reference_id || descriptor.province_count != identity.province_count) return {MapLayerValidationError::InconsistentMapIdentity};
        const auto* support = FindSupport(descriptor.kind, supported_formats);
        if (support == nullptr) return {MapLayerValidationError::MissingDataFormatSupport};
        // Major versions must match. Older minor versions remain compatible; newer minor versions may add fields this reader does not know.
        if (descriptor.data_format_major != support->major || descriptor.data_format_minor > support->maximum_minor) return {MapLayerValidationError::UnsupportedDataFormatVersion};
    }
    if (!layer_seen[Index(MapLayerKind::Province)]) return {MapLayerValidationError::MissingProvinceLayer};
    return {};
}
MapLayerValidationResult ValidateProvinceReferences(const MapLayerDescriptor& province, const std::string_view era_map_id, const std::span<const std::uint32_t> province_ids) noexcept {
    if (province.kind != MapLayerKind::Province) return {MapLayerValidationError::WrongReferenceLayer};
    if (province.era_map_id.empty() || province.province_count == 0U) return {MapLayerValidationError::InvalidDescriptor};
    if (era_map_id != province.era_map_id) return {MapLayerValidationError::CrossEraReference};
    for (const auto province_id : province_ids) if (province_id >= province.province_count) return {MapLayerValidationError::ProvinceIdOutOfRange};
    return {};
}
}  // namespace strategos::map
