#include "strategos/map/map_layer_descriptor.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
using namespace strategos::map;

bool Check(const bool condition, const char* message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

constexpr LayerMemoryBudget kLayerMax{1024, 1024, 1024};
constexpr MapDescriptorLimits kTotals{4096, 4096, 4096};

std::array<LayerCompatibility, 5> Compatibility() {
    return {{
        {MapLayerId::kProvince, 1, 2, 0x03U, kLayerMax},
        {MapLayerId::kTopology, 1, 2, 0x07U, kLayerMax},
        {MapLayerId::kElevation, 1, 1, 0x01U, kLayerMax},
        {MapLayerId::kTerrain, 1, 1, 0x03U, kLayerMax},
        {MapLayerId::kPolitical, 1, 1, 0x01U, kLayerMax}
    }};
}

std::array<MapLayerDescriptor, 5> Layers() {
    return {{
        {MapLayerId::kProvince, {1, 0, 0}, true, 0, 0, "province/manifest.bin", {512, 256, 64}},
        {MapLayerId::kTopology, {1, 2, 0}, false, 0x03U, 0x01U, "topology/manifest.bin", {128, 64, 32}},
        {MapLayerId::kElevation, {1, 0, 0}, false, 0, 0, "elevation/manifest.bin", {128, 128, 32}},
        {MapLayerId::kTerrain, {1, 0, 0}, false, 0, 0, "terrain/manifest.bin", {128, 64, 32}},
        {MapLayerId::kPolitical, {1, 0, 0}, false, 0, 0, "political/manifest.bin", {128, 64, 32}}
    }};
}

MapDescriptor Descriptor(const std::span<const MapLayerDescriptor> layers) {
    return {"synthetic-200", "revision-1", "local-cartesian-v1", 200, layers};
}

bool AcceptsValidFiveLayerDescriptor() {
    auto layers = Layers();
    const auto compatibility = Compatibility();
    const auto result = ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals);
    return Check(result.ok(), "valid five-layer descriptor accepted");
}

bool RejectsDuplicateAndUnsafePaths() {
    auto layers = Layers();
    const auto compatibility = Compatibility();
    layers[2].id = MapLayerId::kTopology;
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
               MapDescriptorCode::kDuplicateLayer, "duplicate layer ID rejected")) return false;

    layers = Layers();
    layers[2].manifest_path = "../outside.bin";
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
               MapDescriptorCode::kInvalidManifestPath, "parent traversal rejected")) return false;

    layers = Layers();
    layers[2].manifest_path = layers[1].manifest_path;
    return Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
                 MapDescriptorCode::kDuplicateManifestPath, "duplicate manifest path rejected");
}

bool EnforcesCompatibilityAndBudgets() {
    auto layers = Layers();
    const auto compatibility = Compatibility();
    layers[1].required = true;
    layers[1].version.major = 9;
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
               MapDescriptorCode::kUnsupportedMajorVersion, "unsupported required major rejected")) return false;

    layers = Layers();
    layers[1].required = false;
    layers[1].version.major = 9;
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).ok(),
               "unsupported optional layer can be skipped")) return false;

    layers = Layers();
    layers[1].required_feature_flags = 0x08U;
    layers[1].feature_flags = 0x08U;
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
               MapDescriptorCode::kUnsupportedRequiredFeature, "unknown required feature rejected")) return false;

    layers = Layers();
    layers[0].budget.cpu_bytes = 2048;
    return Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
                 MapDescriptorCode::kLayerBudgetExceeded, "per-layer budget enforced");
}

bool EnforcesRequiredProvinceAndAggregateBudget() {
    auto layers = Layers();
    const auto compatibility = Compatibility();
    layers[0].required = false;
    if (!Check(ValidateMapDescriptor(Descriptor(layers), compatibility, kTotals).code ==
               MapDescriptorCode::kMissingProvinceLayer, "optional province layer rejected")) return false;

    layers = Layers();
    const MapDescriptorLimits tiny{600, 4096, 4096};
    return Check(ValidateMapDescriptor(Descriptor(layers), compatibility, tiny).code ==
                 MapDescriptorCode::kTotalBudgetExceeded, "aggregate CPU budget enforced");
}

bool ValidatesExactProvinceReferences() {
    auto layers = Layers();
    const auto descriptor = Descriptor(layers);
    if (!Check(ValidateProvinceReference("synthetic-200", "revision-1", 199, descriptor).ok(),
               "matching map/revision and final province accepted")) return false;
    if (!Check(ValidateProvinceReference("other-map", "revision-1", 1, descriptor).code ==
               MapReferenceCode::kWrongEraMap, "cross-era map reference rejected")) return false;
    if (!Check(ValidateProvinceReference("synthetic-200", "revision-2", 1, descriptor).code ==
               MapReferenceCode::kWrongRevision, "stale revision rejected")) return false;
    return Check(ValidateProvinceReference("synthetic-200", "revision-1", 200, descriptor).code ==
                 MapReferenceCode::kProvinceOutOfRange, "out-of-range province ID rejected");
}
}  // namespace

int main() {
    if (!AcceptsValidFiveLayerDescriptor() || !RejectsDuplicateAndUnsafePaths() ||
        !EnforcesCompatibilityAndBudgets() || !EnforcesRequiredProvinceAndAggregateBudget() ||
        !ValidatesExactProvinceReferences()) return EXIT_FAILURE;
    std::cout << "Map layer descriptor tests passed.\n";
    return EXIT_SUCCESS;
}
