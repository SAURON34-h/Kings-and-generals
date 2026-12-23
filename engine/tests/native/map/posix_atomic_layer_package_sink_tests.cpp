#include "strategos/map/posix_atomic_layer_package_sink.hpp"
#include "strategos/map/map_layer_catalog_reader.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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
std::string Text(const std::vector<std::byte>& bytes) {
    std::string result;
    for (const auto b : bytes) result.push_back(static_cast<char>(std::to_integer<unsigned char>(b)));
    return result;
}
class Stream final : public LayerPayloadStream {
public:
    Stream(std::vector<std::byte> bytes, bool fail) : bytes_(std::move(bytes)), fail_(fail) {}
    LayerPayloadReadStatus Read(std::span<std::byte> destination, std::size_t& count) noexcept override {
        count = 0;
        if (fail_) return LayerPayloadReadStatus::kError;
        if (offset_ == bytes_.size()) return LayerPayloadReadStatus::kEnd;
        count = std::min(destination.size(), bytes_.size() - offset_);
        std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset_), count, destination.begin());
        offset_ += count;
        return LayerPayloadReadStatus::kData;
    }
private:
    std::vector<std::byte> bytes_;
    std::size_t offset_ = 0;
    bool fail_ = false;
};
class Source final : public LayerPackageInputSource {
public:
    std::array<std::vector<std::byte>, kMapLayerCount> payloads{};
    std::array<bool, kMapLayerCount> present{};
    std::array<bool, kMapLayerCount> fail{};
    LayerPayloadStream* Open(MapLayerKind kind) noexcept override {
        const auto index = static_cast<std::size_t>(static_cast<std::uint8_t>(kind) - 1U);
        if (!present[index]) return nullptr;
        return new Stream(payloads[index], fail[index]);
    }
    void Close(LayerPayloadStream& stream) noexcept override { delete &stream; }
};
StgLayerCatalog Catalog() {
    StgLayerCatalog catalog;
    catalog.map_set_id = "test-world";
    catalog.era_map_id = "test-era";
    catalog.coordinate_reference_id = "equirect-v1";
    catalog.era_map_revision = 1;
    catalog.province_count = 2;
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
bool ReadActive(const std::filesystem::path& root, std::string& generation) {
    std::ifstream file(root / "active.stglayer", std::ios::binary);
    if (!file) return false;
    std::getline(file, generation);
    return !generation.empty() && generation.find('/') == std::string::npos &&
           generation.find('\\') == std::string::npos && generation != "." && generation != "..";
}
bool PublishesAndAtomicallySwitchesPointer() {
    const auto root = std::filesystem::temp_directory_path() /
        ("strategos-stglayer-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    PosixAtomicLayerPackageSink sink(root);
    Source source;
    source.present[0] = true;
    source.present[1] = true;
    source.payloads[0] = Bytes("province-v1");
    source.payloads[1] = Bytes("topology-v1");
    const auto support = Supports();
    const auto limits = Limits();
    auto result = PublishLayerPackage(Catalog(), support, limits, source, sink);
    if (!Check(result.ok(), "first package commits")) return false;

    std::string first_generation;
    if (!Check(ReadActive(root, first_generation), "active pointer is present and safe")) return false;
    const auto first_package = root / "packages" / first_generation;
    if (!Check(Text([&] {
        std::ifstream f(first_package / "province/data.bin", std::ios::binary);
        std::vector<char> chars((std::istreambuf_iterator<char>(f)), {});
        std::vector<std::byte> bytes;
        for (const unsigned char c : chars) bytes.push_back(static_cast<std::byte>(c));
        return bytes;
    }()) == "province-v1", "first generation payload exists")) return false;

    source.payloads[0] = Bytes("province-v2");
    source.payloads[1] = Bytes("topology-v2");
    result = PublishLayerPackage(Catalog(), support, limits, source, sink);
    if (!Check(result.ok(), "replacement package commits")) return false;
    std::string second_generation;
    if (!Check(ReadActive(root, second_generation) && second_generation != first_generation,
               "active pointer switches to a new immutable generation")) return false;
    if (!Check(Text([&] {
        std::ifstream f(root / "packages" / second_generation / "province/data.bin", std::ios::binary);
        std::vector<char> chars((std::istreambuf_iterator<char>(f)), {});
        std::vector<std::byte> bytes;
        for (const unsigned char c : chars) bytes.push_back(static_cast<std::byte>(c));
        return bytes;
    }()) == "province-v2", "new generation is complete")) return false;
    if (!Check(std::filesystem::exists(first_package / "province/data.bin"),
               "old generation remains available for existing readers")) return false;

    source.fail[0] = true;
    result = PublishLayerPackage(Catalog(), support, limits, source, sink);
    std::string after_failure;
    const bool preserved = ReadActive(root, after_failure) && after_failure == second_generation;
    std::filesystem::remove_all(root, error);
    return Check(result.code == LayerPackagePublishCode::kRequiredLayerReadFailed && preserved,
                 "failed publication leaves active pointer unchanged");
}

bool WriterLockAndStaleCleanup() {
    const auto root = std::filesystem::temp_directory_path() /
        ("strategos-writer-lock-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code error;
    std::filesystem::create_directories(root / ".staging-abandoned", error);
    if (error) return Check(false, "create abandoned staging fixture");
    {
        std::ofstream stale(root / ".active-abandoned.tmp", std::ios::binary);
        stale << "incomplete";
    }
    PosixAtomicLayerPackageSink first(root);
    PosixAtomicLayerPackageSink second(root);
    if (!Check(first.Begin(), "first writer acquires exclusive package lock")) return false;
    if (!Check(!std::filesystem::exists(root / ".staging-abandoned") &&
               !std::filesystem::exists(root / ".active-abandoned.tmp"),
               "exclusive writer cleans abandoned staging and pointer temporaries")) return false;
    if (!Check(!second.Begin(), "concurrent writer cannot enter active transaction")) return false;
    first.Abort();
    if (!Check(second.Begin(), "second writer acquires lock after first aborts")) return false;
    second.Abort();
    std::filesystem::remove_all(root, error);
    return Check(!error, "writer lock test cleanup succeeds");
}
}  // namespace
int main() {
    if (!PublishesAndAtomicallySwitchesPointer() || !WriterLockAndStaleCleanup()) return EXIT_FAILURE;
    std::cout << "POSIX atomic layer package sink tests passed.\n";
    return EXIT_SUCCESS;
}
