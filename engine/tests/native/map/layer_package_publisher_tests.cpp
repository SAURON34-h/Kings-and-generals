#include "strategos/map/layer_package_publisher.hpp"
#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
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
    explicit MemoryStream(std::vector<std::byte> bytes, bool fail = false) : bytes_(std::move(bytes)), fail_(fail) {}
    LayerPayloadReadStatus Read(std::span<std::byte> out, std::size_t& count) noexcept override {
        count = 0;
        if (fail_) return LayerPayloadReadStatus::kError;
        if (offset_ == bytes_.size()) return LayerPayloadReadStatus::kEnd;
        count = std::min(out.size(), bytes_.size() - offset_);
        std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(offset_), count, out.begin());
        offset_ += count;
        return LayerPayloadReadStatus::kData;
    }
private:
    std::vector<std::byte> bytes_;
    std::size_t offset_ = 0;
    bool fail_ = false;
};
class MemorySource final : public LayerPackageInputSource {
public:
    std::array<std::vector<std::byte>, kMapLayerCount> payloads{};
    std::array<bool, kMapLayerCount> present{};
    std::array<bool, kMapLayerCount> fail{};
    std::size_t open_count = 0;
    std::size_t close_count = 0;
    LayerPayloadStream* Open(MapLayerKind kind) noexcept override {
        const auto index = static_cast<std::size_t>(static_cast<std::uint8_t>(kind) - 1U);
        if (!present[index]) return nullptr;
        ++open_count;
        return new MemoryStream(payloads[index], fail[index]);
    }
    void Close(LayerPayloadStream& stream) noexcept override {
        ++close_count;
        delete &stream;
    }
};
class MemorySink final : public LayerPackageTransactionSink {
public:
    std::map<std::string, std::vector<std::byte>> published;
    std::map<std::string, std::vector<std::byte>> staging;
    std::string current;
    bool fail_write = false;
    bool fail_commit = false;
    bool began = false;
    bool committed = false;
    bool Begin() noexcept override { began = true; staging.clear(); return true; }
    bool BeginFile(std::string_view path) noexcept override {
        current.assign(path);
        staging[current].clear();
        return true;
    }
    bool WriteFileChunk(std::span<const std::byte> bytes) noexcept override {
        if (fail_write) return false;
        auto& target = staging[current];
        target.insert(target.end(), bytes.begin(), bytes.end());
        return true;
    }
    bool EndFile() noexcept override { current.clear(); return true; }
    void CancelFile() noexcept override { staging.erase(current); current.clear(); }
    bool CommitAtomically() noexcept override {
        if (fail_commit) return false;
        published = staging;
        staging.clear();
        committed = true;
        return true;
    }
    void Abort() noexcept override { staging.clear(); current.clear(); }
};
StgLayerCatalog MakeCatalog() {
    StgLayerCatalog catalog;
    catalog.map_set_id = "world";
    catalog.era_map_id = "medieval";
    catalog.coordinate_reference_id = "equirect-v1";
    catalog.era_map_revision = 3;
    catalog.province_count = 200;
    const auto add = [&](MapLayerKind kind, bool required, std::string path, std::uint32_t dependencies = 0U) {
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
        entry.dependencies = dependencies;
        entry.manifest_path = std::move(path);
        entry.content_sha256.fill(std::byte{0x01});
        catalog.layers.push_back(std::move(entry));
    };
    add(MapLayerKind::Province, true, "province/data.bin");
    add(MapLayerKind::Topology, false, "topology/data.bin");
    add(MapLayerKind::Terrain, false, "terrain/data.bin", 2U);
    return catalog;
}
std::array<MapLayerDataFormatSupport, kMapLayerCount> Supports() {
    return {{{MapLayerKind::Province, 1, 0}, {MapLayerKind::Topology, 1, 0},
             {MapLayerKind::Elevation, 1, 0}, {MapLayerKind::Terrain, 1, 0},
             {MapLayerKind::Political, 1, 0}}};
}
std::array<LayerPayloadLimit, kMapLayerCount> Limits(std::uint64_t maximum = 1024) {
    return {{{MapLayerKind::Province, maximum}, {MapLayerKind::Topology, maximum},
             {MapLayerKind::Elevation, maximum}, {MapLayerKind::Terrain, maximum},
             {MapLayerKind::Political, maximum}}};
}
bool PublishesCompletePackage() {
    auto catalog = MakeCatalog();
    MemorySource source;
    source.present[0] = true;
    source.present[1] = true;
    source.payloads[0] = Bytes("province bytes");
    source.payloads[1] = Bytes("topology bytes");
    MemorySink sink;
    const auto support = Supports();
    const auto limits = Limits();
    const auto result = PublishLayerPackage(catalog, support, limits, source, sink);
    if (!Check(result.ok() && result.layers_published == 2, "required and optional payloads publish")) return false;
    if (!Check(source.open_count == 2 && source.close_count == 2, "all opened streams are closed")) return false;
    if (!Check(sink.committed && sink.published.size() == 3, "catalog is published with payloads")) return false;
    StgLayerCatalog parsed;
    const auto& catalog_bytes = sink.published[std::string(kStgLayerCatalogPackagePath)];
    if (!Check(StgLayerCatalogReader::Read(catalog_bytes, support, parsed).ok(), "published catalog parses")) return false;
    if (!Check(parsed.layers.size() == 2 && parsed.layers[0].content_sha256 == ComputeSha256(source.payloads[0]), "catalog digest matches written payload")) return false;
    return Check(sink.published["province/data.bin"] == source.payloads[0] &&
                 sink.published["topology/data.bin"] == source.payloads[1], "payload bytes preserved");
}
bool OptionalFailureIsolated() {
    auto catalog = MakeCatalog();
    MemorySource source;
    source.present[0] = true;
    source.present[1] = true;
    source.fail[1] = true;
    source.present[3] = true;
    source.payloads[3] = Bytes("terrain depends on topology");
    source.payloads[0] = Bytes("province");
    source.payloads[1] = Bytes("bad optional");
    MemorySink sink;
    const auto support = Supports();
    const auto limits = Limits();
    const auto result = PublishLayerPackage(catalog, support, limits, source, sink);
    if (!Check(result.ok() && result.layers_published == 1, "unreadable optional layer omitted")) return false;
    StgLayerCatalog parsed;
    if (!Check(StgLayerCatalogReader::Read(sink.published[std::string(kStgLayerCatalogPackagePath)], support, parsed).ok(), "catalog with omitted optional layer parses")) return false;
    return Check(parsed.layers.size() == 1 && parsed.layers[0].descriptor.kind == MapLayerKind::Province &&
                 !sink.published.contains("topology/data.bin") && !sink.published.contains("terrain/data.bin") &&
                 source.open_count == 2, "optional failure prunes dependants before opening them");
}
bool RequiredFailureRollsBack() {
    auto catalog = MakeCatalog();
    MemorySource source;
    source.present[0] = true;
    source.fail[0] = true;
    MemorySink sink;
    sink.published["old-package"] = Bytes("keep");
    const auto support = Supports();
    const auto limits = Limits();
    const auto result = PublishLayerPackage(catalog, support, limits, source, sink);
    return Check(result.code == LayerPackagePublishCode::kRequiredLayerReadFailed &&
                 sink.published.size() == 1 && sink.published.contains("old-package") &&
                 source.close_count == 1, "required failure aborts without replacing old package");
}
bool SizeAndCommitFailuresRollBack() {
    auto catalog = MakeCatalog();
    MemorySource source;
    source.present[0] = true;
    source.payloads[0] = Bytes("payload larger than limit");
    MemorySink sink;
    sink.published["old"] = Bytes("unchanged");
    const auto support = Supports();
    auto limits = Limits(4);
    auto result = PublishLayerPackage(catalog, support, limits, source, sink);
    if (!Check(result.code == LayerPackagePublishCode::kLayerSizeLimitExceeded &&
               sink.published.contains("old"), "size limit aborts transaction")) return false;
    source.payloads[0] = Bytes("ok");
    sink.fail_commit = true;
    limits = Limits();
    result = PublishLayerPackage(catalog, support, limits, source, sink);
    return Check(result.code == LayerPackagePublishCode::kSinkFailure &&
                 sink.published.contains("old") && sink.published["old"] == Bytes("unchanged"),
                 "failed atomic commit preserves old package");
}
}  // namespace
int main() {
    if (!PublishesCompletePackage() || !OptionalFailureIsolated() ||
        !RequiredFailureRollsBack() || !SizeAndCommitFailuresRollBack()) return EXIT_FAILURE;
    std::cout << "STGLYR01 package publisher tests passed.\n";
    return EXIT_SUCCESS;
}
