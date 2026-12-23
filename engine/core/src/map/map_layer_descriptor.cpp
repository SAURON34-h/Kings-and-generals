#include "strategos/map/map_layer_descriptor.hpp"

#include <algorithm>
#include <limits>

namespace strategos::map {
namespace {

bool KnownLayer(const MapLayerId id) noexcept {
    const auto value = static_cast<std::uint8_t>(id);
    return value >= static_cast<std::uint8_t>(MapLayerId::kProvince) &&
           value <= static_cast<std::uint8_t>(MapLayerId::kPolitical);
}

bool SafeManifestPath(const std::string_view path) noexcept {
    if (path.empty() || path.front() == '/' || path.find('\\') != std::string_view::npos ||
        path.find('\0') != std::string_view::npos) return false;

    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t end = path.find('/', begin);
        const std::size_t length = (end == std::string_view::npos ? path.size() : end) - begin;
        const auto segment = path.substr(begin, length);
        if (segment.empty() || segment == "." || segment == "..") return false;
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return true;
}

bool AddWithin(std::uint64_t& total, const std::uint64_t value,
               const std::uint64_t maximum) noexcept {
    if (value > maximum || total > maximum - value) return false;
    total += value;
    return true;
}

const LayerCompatibility* FindCompatibility(
    const std::span<const LayerCompatibility> entries, const MapLayerId id) noexcept {
    const auto found = std::find_if(entries.begin(), entries.end(),
        [id](const LayerCompatibility& entry) { return entry.id == id; });
    return found == entries.end() ? nullptr : &*found;
}

}  // namespace

MapDescriptorResult ValidateMapDescriptor(
    const MapDescriptor& descriptor,
    const std::span<const LayerCompatibility> compatibility,
    const MapDescriptorLimits& limits) noexcept {
    if (descriptor.era_map_id.empty() || descriptor.revision.empty() ||
        descriptor.coordinate_reference.empty())
        return {MapDescriptorCode::kMissingIdentity, MapLayerId::kProvince, 0};
    if (descriptor.province_count == 0U)
        return {MapDescriptorCode::kInvalidProvinceCount, MapLayerId::kProvince, 0};

    std::array<bool, 6> seen{};
    std::uint64_t total_cpu = 0, total_gpu = 0, total_staging = 0;
    bool province_present = false;

    for (std::size_t i = 0; i < descriptor.layers.size(); ++i) {
        const auto& layer = descriptor.layers[i];
        if (!KnownLayer(layer.id))
            return {MapDescriptorCode::kUnknownLayer, layer.id, static_cast<std::uint32_t>(i)};
        const auto id = static_cast<std::size_t>(layer.id);
        if (seen[id])
            return {MapDescriptorCode::kDuplicateLayer, layer.id, static_cast<std::uint32_t>(i)};
        seen[id] = true;
        if (layer.id == MapLayerId::kProvince) province_present = true;

        if (!SafeManifestPath(layer.manifest_path))
            return {MapDescriptorCode::kInvalidManifestPath, layer.id, static_cast<std::uint32_t>(i)};
        for (std::size_t j = 0; j < i; ++j) {
            if (descriptor.layers[j].manifest_path == layer.manifest_path)
                return {MapDescriptorCode::kDuplicateManifestPath, layer.id, static_cast<std::uint32_t>(i)};
        }

        const auto* supported = FindCompatibility(compatibility, layer.id);
        if (supported == nullptr)
            return {MapDescriptorCode::kUnknownLayer, layer.id, static_cast<std::uint32_t>(i)};

        if (layer.version.major < supported->minimum_major ||
            layer.version.major > supported->maximum_major) {
            if (layer.required)
                return {MapDescriptorCode::kUnsupportedMajorVersion, layer.id, static_cast<std::uint32_t>(i)};
        } else {
            if ((layer.required_feature_flags & ~layer.feature_flags) != 0U)
                return {MapDescriptorCode::kInvalidFeatureFlags, layer.id, static_cast<std::uint32_t>(i)};
            if ((layer.required_feature_flags & ~supported->supported_features) != 0U)
                return {MapDescriptorCode::kUnsupportedRequiredFeature, layer.id, static_cast<std::uint32_t>(i)};
        }

        if (layer.budget.cpu_bytes > supported->maximum_budget.cpu_bytes ||
            layer.budget.gpu_bytes > supported->maximum_budget.gpu_bytes ||
            layer.budget.staging_bytes > supported->maximum_budget.staging_bytes)
            return {MapDescriptorCode::kLayerBudgetExceeded, layer.id, static_cast<std::uint32_t>(i)};

        if (!AddWithin(total_cpu, layer.budget.cpu_bytes, limits.total_cpu_bytes) ||
            !AddWithin(total_gpu, layer.budget.gpu_bytes, limits.total_gpu_bytes) ||
            !AddWithin(total_staging, layer.budget.staging_bytes, limits.total_staging_bytes))
            return {MapDescriptorCode::kTotalBudgetExceeded, layer.id, static_cast<std::uint32_t>(i)};
    }

    if (!province_present)
        return {MapDescriptorCode::kMissingProvinceLayer, MapLayerId::kProvince, 0};
    const auto province = std::find_if(descriptor.layers.begin(), descriptor.layers.end(),
        [](const MapLayerDescriptor& layer) { return layer.id == MapLayerId::kProvince; });
    if (province == descriptor.layers.end() || !province->required)
        return {MapDescriptorCode::kMissingProvinceLayer, MapLayerId::kProvince, 0};

    return {};
}

MapReferenceResult ValidateProvinceReference(
    const std::string_view reference_map_id,
    const std::string_view reference_revision,
    const std::uint32_t province_id,
    const MapDescriptor& target) noexcept {
    if (reference_map_id != target.era_map_id) return {MapReferenceCode::kWrongEraMap};
    if (reference_revision != target.revision) return {MapReferenceCode::kWrongRevision};
    if (province_id >= target.province_count) return {MapReferenceCode::kProvinceOutOfRange};
    return {};
}

}  // namespace strategos::map
