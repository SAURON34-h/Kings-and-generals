#include "strategos/map/posix_atomic_layer_package_sink.hpp"
#include "strategos/map/posix_active_layer_package_reader.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using namespace strategos::map;
bool Check(bool value, std::string_view message) {
    if (!value) std::cerr << "FAILED: " << message << '\n';
    return value;
}
std::vector<std::byte> Bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const unsigned char c : text) result.push_back(static_cast<std::byte>(c));
    return result;
}
class MemoryStream final : public LayerPayloadStream {
public:
    explicit MemoryStream(std::vector<std::byte> bytes) : bytes_(std::move(bytes)) {}
    LayerPayloadReadStatus Read(std::span<std::byte> destination, std::size_t& count) noexcept override {
        count = 0;
        if (offset_ == bytes_.size()) return LayerPayloadReadStatus::kEnd;
        count = std::min(destination.size(), bytes_.size() - offset_);
        std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset_), count, destination.begin());
        offset_ += count;
        return LayerPayloadReadStatus::kData;
    }
private:
    std::vector<std::byte> bytes_;
    std::size_t offset_ = 0;
};
class MemorySource final : public LayerPackageInputSource {
public:
    std::array<std::vector<std::byte>, kMapLayerCount> payloads{};
    std::array<bool, kMapLayerCount> present{};
    LayerPayloadStream* Open(MapLayerKind kind) noexcept override {
        const auto index = static_cast<std::size_t>(static_cast<std::uint8_t>(kind) - 1U);
        if (!present[index]) return nullptr;
        return new MemoryStream(payloads[index]);
    }
    void Close(LayerPayloadStream& stream) noexcept override { delete &stream; }
};
StgLayerCatalog MakeCatalog() {
    StgLayerCatalog catalog;
    catalog.map_set_id = "world";
    catalog.era_map_id = "medieval";
    catalog.coordinate_reference_id = "equirect-v1";
    catalog.era_map_revision = 4;
    catalog.province_count = 200;
    for (const auto [kind, required, path] : std::array{
             std::tuple{MapLayerKind::Province, true, "province/data.bin"},
             std::tuple{MapLayerKind::Topology, false, "topology/data.bin"}}) {
        StgLayerCatalogEntry entry;
        entry.descriptor.kind = kind;
        entry.descriptor.descriptor_schema_major = 1;
        entry.descriptor.data_format_major = 1;
        entry.descriptor.map_set_id = catalog.map_set_id;
        entry.descriptor.era_map_id = catalog.era_map_id;
        entry.descriptor.era_map_revision = catalog.era_map_revision;
        entry.descriptor.coordinate_reference_id = catalog.coordinate_reference_id;
        entry.descriptor.province_count = catalog.province_count;
        entry.required = required;
        entry.manifest_path = path;
        entry.content_sha256.fill(std::byte{0x01});
        catalog.layers.push_back(std::move(entry));
    }
    return catalog;
}
std::array<MapLayerDataFormatSupport, kMapLayerCount> Supports() {
    return {{{MapLayerKind::Province, 1, 0}, {MapLayerKind::Topology, 1, 0},
             {MapLayerKind::Elevation, 1, 0}, {MapLayerKind::Terrain, 1, 0},
             {MapLayerKind::Political, 1, 0}}};
}
std::array<LayerPayloadLimit, kMapLayerCount> Limits() {
    return {{{MapLayerKind::Province, 1024}, {MapLayerKind::Topology, 1024},
             {MapLayerKind::Elevation, 1024}, {MapLayerKind::Terrain, 1024},
             {MapLayerKind::Political, 1024}}};
}
bool WriteText(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}
bool ReadsAndPreflightsActiveGeneration() {
    const auto root = std::filesystem::temp_directory_path() /
        ("strategos-active-reader-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    PosixAtomicLayerPackageSink sink(root);
    MemorySource source;
    source.present[0] = true;
    source.present[1] = true;
    source.payloads[0] = Bytes("province-good");
    source.payloads[1] = Bytes("topology-good");
    const auto support = Supports();
    const auto limits = Limits();
    const auto published = PublishLayerPackage(MakeCatalog(), support, limits, source, sink);
    if (!Check(published.ok(), "fixture package publishes")) return false;

    StgLayerCatalog loaded;
    const auto ready = ReadActiveLayerPackage(root, support, limits, loaded);
    if (!Check(ready.ready() && loaded.layers.size() == 2 && loaded.era_map_id == "medieval",
               "active pointer resolves and all payloads verify")) return false;
    const auto package = root / "packages" / ready.generation_id;

    if (!Check(WriteText(package / "topology/data.bin", "corrupt optional"), "optional payload can be mutated for test")) return false;
    StgLayerCatalog optional_loaded;
    const auto optional_result = ReadActiveLayerPackage(root, support, limits, optional_loaded);
    if (!Check(optional_result.ready() && optional_result.preflight.layer_count == 2,
               "corrupt optional layer does not block package readiness")) return false;
    if (!Check(optional_result.preflight.layers[1].status == LayerPackageLayerStatus::kOptionalRejected,
               "optional digest mismatch is reported per layer")) return false;

    if (!Check(WriteText(package / "province/data.bin", "corrupt required"), "required payload can be mutated for test")) return false;
    StgLayerCatalog unchanged;
    unchanged.map_set_id = "sentinel";
    const auto required_result = ReadActiveLayerPackage(root, support, limits, unchanged);
    if (!Check(required_result.code == PosixActivePackageCode::kPayloadPreflightFailed &&
               unchanged.map_set_id == "sentinel", "required digest failure rejects package without changing destination")) return false;

    const bool pointer_written = WriteText(root / "active.stglayer", "../escape\n");
    const auto pointer_result = ReadActiveLayerPackage(root, support, limits, unchanged);
    std::filesystem::remove_all(root, error);
    return Check(pointer_written && pointer_result.code == PosixActivePackageCode::kInvalidPointer,
                 "path traversal in active pointer is rejected");
}

bool ReaderLeaseProtectsOldGenerationDuringCollection() {
    const auto root = std::filesystem::temp_directory_path() /
        ("strategos-generation-gc-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    const auto support = Supports();
    const auto limits = Limits();
    MemorySource source;
    source.present[0] = true;
    source.present[1] = true;
    source.payloads[0] = Bytes("province-v1");
    source.payloads[1] = Bytes("topology-v1");
    PosixAtomicLayerPackageSink first_sink(root);
    if (!Check(PublishLayerPackage(MakeCatalog(), support, limits, source, first_sink).ok(),
               "first generation publishes for lease test")) return false;

    StgLayerCatalog first_catalog;
    auto old_reader = ReadActiveLayerPackage(root, support, limits, first_catalog);
    if (!Check(old_reader.ready() && old_reader.reader_lease != nullptr,
               "active reader receives a generation lease")) return false;
    const auto old_generation_path = root / "packages" / old_reader.generation_id;

    source.payloads[0] = Bytes("province-v2");
    source.payloads[1] = Bytes("topology-v2");
    PosixAtomicLayerPackageSink second_sink(root);
    if (!Check(PublishLayerPackage(MakeCatalog(), support, limits, source, second_sink).ok(),
               "replacement generation publishes while old reader remains open")) return false;

    std::size_t removed = 0;
    if (!Check(CollectUnusedLayerPackageGenerations(root, removed) && removed == 0 &&
               std::filesystem::exists(old_generation_path),
               "GC preserves an inactive generation with a live reader lease")) return false;

    old_reader.reader_lease.reset();
    if (!Check(CollectUnusedLayerPackageGenerations(root, removed) && removed == 1 &&
               !std::filesystem::exists(old_generation_path),
               "GC reclaims the inactive generation after its reader lease ends")) return false;

    StgLayerCatalog active_catalog;
    auto active_reader = ReadActiveLayerPackage(root, support, limits, active_catalog);
    const bool active_survives = active_reader.ready() &&
        std::filesystem::exists(root / "packages" / active_reader.generation_id);
    std::filesystem::remove_all(root, error);
    return Check(active_survives, "GC never removes the active generation");
}
}  // namespace
int main() {
    if (!ReadsAndPreflightsActiveGeneration() || !ReaderLeaseProtectsOldGenerationDuringCollection()) return EXIT_FAILURE;
    std::cout << "POSIX active layer package reader tests passed.\n";
    return EXIT_SUCCESS;
}
