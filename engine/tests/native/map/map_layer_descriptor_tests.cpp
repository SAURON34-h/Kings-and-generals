#include "strategos/map/map_layer_descriptor.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using strategos::map::MapLayerDescriptor;
using strategos::map::MapLayerKind;
using strategos::map::MapLayerValidationError;
using strategos::map::ValidateMapLayerSet;
using strategos::map::ValidateProvinceReferences;

bool Check(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

MapLayerDescriptor Descriptor(const MapLayerKind kind) {
    MapLayerDescriptor value;
    value.kind = kind;
    value.map_set_id = "world";
    value.era_map_id = "medieval-1200";
    value.era_map_revision = 3;
    value.coordinate_reference_id = "equirectangular-v1";
    value.data_format_major = kind == MapLayerKind::Province ? 2 : 1;
    value.province_count = 200;
    return value;
}

bool ValidLayerSetAndMinorCompatibility() {
    auto province = Descriptor(MapLayerKind::Province);
    auto geography = Descriptor(MapLayerKind::Geography);
    auto political = Descriptor(MapLayerKind::Political);
    geography.descriptor_schema_minor = 4;
    const std::vector<MapLayerDescriptor> layers{geography, political, province};
    return Check(ValidateMapLayerSet(layers).ok(),
                 "independent layer data versions share one era-map identity");
}

bool RejectInvalidSets() {
    auto province = Descriptor(MapLayerKind::Province);
    auto geography = Descriptor(MapLayerKind::Geography);
    auto duplicate = ValidateMapLayerSet(
        std::vector<MapLayerDescriptor>{province, province});
    if (!Check(duplicate.error == MapLayerValidationError::DuplicateLayerKind,
               "duplicate layer kind rejected")) return false;

    auto missing = ValidateMapLayerSet(std::vector<MapLayerDescriptor>{geography});
    if (!Check(missing.error == MapLayerValidationError::MissingProvinceLayer,
               "layer set without province foundation rejected")) return false;

    geography.era_map_revision++;
    auto mismatch = ValidateMapLayerSet(
        std::vector<MapLayerDescriptor>{province, geography});
    if (!Check(mismatch.error == MapLayerValidationError::InconsistentMapIdentity,
               "different era-map revisions rejected")) return false;

    geography = Descriptor(MapLayerKind::Geography);
    geography.descriptor_schema_major = 2;
    auto schema = ValidateMapLayerSet(
        std::vector<MapLayerDescriptor>{province, geography});
    return Check(schema.error == MapLayerValidationError::UnsupportedDescriptorSchema,
                 "unknown descriptor schema major rejected");
}

bool ValidateCrossLayerProvinceReferences() {
    const auto province = Descriptor(MapLayerKind::Province);
    const std::vector<std::uint32_t> valid_ids{0, 7, 199};
    if (!Check(ValidateProvinceReferences(province, "medieval-1200", valid_ids).ok(),
               "valid map-local province references accepted")) return false;

    const auto wrong_era = ValidateProvinceReferences(province, "modern-2020", valid_ids);
    if (!Check(wrong_era.error == MapLayerValidationError::CrossEraReference,
               "cross-era province reference rejected")) return false;

    const std::vector<std::uint32_t> invalid_ids{200};
    const auto out_of_range =
        ValidateProvinceReferences(province, "medieval-1200", invalid_ids);
    return Check(out_of_range.error == MapLayerValidationError::ProvinceIdOutOfRange,
                 "province ID outside active map rejected");
}
}  // namespace

int main() {
    if (!ValidLayerSetAndMinorCompatibility() || !RejectInvalidSets() ||
        !ValidateCrossLayerProvinceReferences()) return EXIT_FAILURE;
    std::cout << "Map layer descriptor contract tests passed.\n";
    return EXIT_SUCCESS;
}
