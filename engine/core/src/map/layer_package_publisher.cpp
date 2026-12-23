#include "strategos/map/layer_package_publisher.hpp"

#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace strategos::map {
namespace {
const LayerPayloadLimit* FindLimit(MapLayerKind kind, std::span<const LayerPayloadLimit> limits) noexcept {
    const LayerPayloadLimit* found = nullptr;
    for (const auto& limit : limits) {
        if (limit.kind != kind) continue;
        if (found != nullptr) return nullptr;
        found = &limit;
    }
    return found;
}
bool KnownLayer(MapLayerKind kind) noexcept {
    const auto raw = static_cast<std::uint8_t>(kind);
    return raw >= 1U && raw <= kMapLayerCount;
}
LayerPackagePublishResult Failure(LayerPackageTransactionSink& sink, LayerPackagePublishCode code, MapLayerKind kind) noexcept {
    sink.Abort();
    return {code, kind, 0, 0};
}
}  // namespace

LayerPackagePublishResult PublishLayerPackage(
    StgLayerCatalog catalog,
    std::span<const MapLayerDataFormatSupport> supported_formats,
    std::span<const LayerPayloadLimit> limits,
    LayerPackageInputSource& source,
    LayerPackageTransactionSink& sink) {
    if (catalog.layers.empty() || catalog.layers.size() > kMapLayerCount) {
        return {LayerPackagePublishCode::kInvalidCatalog};
    }

    std::array<bool, kMapLayerCount> seen_limits{};
    for (const auto& limit : limits) {
        if (!KnownLayer(limit.kind) || limit.maximum_bytes == 0U) {
            return {LayerPackagePublishCode::kInvalidLimits};
        }
        const auto index = static_cast<std::size_t>(static_cast<std::uint8_t>(limit.kind) - 1U);
        if (seen_limits[index]) return {LayerPackagePublishCode::kInvalidLimits};
        seen_limits[index] = true;
    }
    for (const auto& entry : catalog.layers) {
        if (!KnownLayer(entry.descriptor.kind) || entry.manifest_path == kStgLayerCatalogPackagePath) {
            return {LayerPackagePublishCode::kInvalidCatalog, entry.descriptor.kind};
        }
        if (FindLimit(entry.descriptor.kind, limits) == nullptr) {
            return {LayerPackagePublishCode::kInvalidLimits, entry.descriptor.kind};
        }
    }

    StgLayerCatalog validation_catalog = catalog;
    for (auto& entry : validation_catalog.layers) entry.content_sha256.fill(std::byte{0x01});
    std::vector<std::byte> validation_bytes;
    if (!StgLayerCatalogWriter::Write(validation_catalog, supported_formats, validation_bytes).ok()) {
        return {LayerPackagePublishCode::kInvalidCatalog};
    }

    std::array<const StgLayerCatalogEntry*, kMapLayerCount> by_kind{};
    for (const auto& entry : catalog.layers) {
        by_kind[static_cast<std::uint8_t>(entry.descriptor.kind) - 1U] = &entry;
    }
    std::array<MapLayerKind, kMapLayerCount> order{};
    std::size_t order_count = 0;
    std::uint32_t scheduled = 0;
    while (order_count < catalog.layers.size()) {
        bool found = false;
        for (std::size_t i = 0; i < kMapLayerCount; ++i) {
            if (by_kind[i] == nullptr || (scheduled & (1U << i)) != 0U) continue;
            if ((by_kind[i]->dependencies & ~scheduled) != 0U) continue;
            order[order_count++] = by_kind[i]->descriptor.kind;
            scheduled |= 1U << i;
            found = true;
            break;
        }
        if (!found) return {LayerPackagePublishCode::kInvalidCatalog};
    }

    if (!sink.Begin()) return Failure(sink, LayerPackagePublishCode::kSinkFailure, MapLayerKind::Province);

    LayerPackagePublishResult result;
    result.code = LayerPackagePublishCode::kPublished;
    std::uint32_t failed_layers = 0;
    for (std::size_t order_index = 0; order_index < order_count; ++order_index) {
        const auto kind = order[order_index];
        auto it = std::find_if(catalog.layers.begin(), catalog.layers.end(),
            [kind](const StgLayerCatalogEntry& entry) { return entry.descriptor.kind == kind; });
        if (it == catalog.layers.end()) continue;
        const auto layer_bit = 1U << (static_cast<std::uint8_t>(kind) - 1U);
        if ((it->dependencies & failed_layers) != 0U) {
            if (it->required) return Failure(sink, LayerPackagePublishCode::kInvalidCatalog, kind);
            failed_layers |= layer_bit;
            catalog.layers.erase(it);
            continue;
        }

        LayerPayloadStream* stream = source.Open(kind);
        if (stream == nullptr) {
            if (it->required) return Failure(sink, LayerPackagePublishCode::kRequiredLayerUnavailable, kind);
            failed_layers |= layer_bit;
            catalog.layers.erase(it);
            continue;
        }

        const auto close_stream = [&]() noexcept { source.Close(*stream); };
        if (!sink.BeginFile(it->manifest_path)) {
            close_stream();
            return Failure(sink, LayerPackagePublishCode::kSinkFailure, kind);
        }

        Sha256Hasher hasher;
        std::array<std::byte, kLayerPayloadVerificationBufferBytes> buffer{};
        std::uint64_t total = 0;
        bool layer_failed = false;
        LayerPackagePublishCode failure_code = LayerPackagePublishCode::kRequiredLayerReadFailed;

        for (;;) {
            std::size_t bytes_read = 0;
            const auto read_status = stream->Read(buffer, bytes_read);
            if (read_status == LayerPayloadReadStatus::kEnd) {
                if (bytes_read != 0U) {
                    layer_failed = true;
                    failure_code = LayerPackagePublishCode::kInvalidReadResult;
                }
                break;
            }
            if (read_status != LayerPayloadReadStatus::kData || bytes_read == 0U || bytes_read > buffer.size()) {
                layer_failed = true;
                failure_code = read_status == LayerPayloadReadStatus::kError
                    ? LayerPackagePublishCode::kRequiredLayerReadFailed
                    : LayerPackagePublishCode::kInvalidReadResult;
                break;
            }
            const auto* limit = FindLimit(kind, limits);
            if (limit == nullptr || total > limit->maximum_bytes || bytes_read > limit->maximum_bytes - total) {
                layer_failed = true;
                failure_code = LayerPackagePublishCode::kLayerSizeLimitExceeded;
                break;
            }
            const auto chunk = std::span<const std::byte>(buffer).first(bytes_read);
            if (!hasher.Update(chunk)) {
                layer_failed = true;
                failure_code = LayerPackagePublishCode::kHashFailure;
                break;
            }
            if (!sink.WriteFileChunk(chunk)) {
                close_stream();
                sink.CancelFile();
                return Failure(sink, LayerPackagePublishCode::kSinkFailure, kind);
            }
            total += bytes_read;
        }

        if (layer_failed) {
            close_stream();
            sink.CancelFile();
            if (it->required) return Failure(sink, failure_code, kind);
            failed_layers |= layer_bit;
            catalog.layers.erase(it);
            continue;
        }

        Sha256Digest digest{};
        if (!hasher.Finalize(digest)) {
            close_stream();
            sink.CancelFile();
            if (it->required) return Failure(sink, LayerPackagePublishCode::kHashFailure, kind);
            failed_layers |= layer_bit;
            catalog.layers.erase(it);
            continue;
        }
        if (!sink.EndFile()) {
            close_stream();
            sink.CancelFile();
            return Failure(sink, LayerPackagePublishCode::kSinkFailure, kind);
        }
        close_stream();
        if (total > std::numeric_limits<std::uint64_t>::max() - result.payload_bytes_published) {
            return Failure(sink, LayerPackagePublishCode::kLayerSizeLimitExceeded, kind);
        }
        it->content_sha256 = digest;
        result.payload_bytes_published += total;
        ++result.layers_published;
    }

    std::vector<std::byte> catalog_bytes;
    const auto serialized = StgLayerCatalogWriter::Write(catalog, supported_formats, catalog_bytes);
    if (!serialized.ok()) return Failure(sink, LayerPackagePublishCode::kCatalogSerializationFailed, MapLayerKind::Province);
    if (!sink.BeginFile(kStgLayerCatalogPackagePath) ||
        !sink.WriteFileChunk(catalog_bytes) ||
        !sink.EndFile()) {
        sink.CancelFile();
        return Failure(sink, LayerPackagePublishCode::kSinkFailure, MapLayerKind::Province);
    }
    if (!sink.CommitAtomically()) return Failure(sink, LayerPackagePublishCode::kSinkFailure, MapLayerKind::Province);
    result.code = LayerPackagePublishCode::kPublished;
    return result;
}

}  // namespace strategos::map
