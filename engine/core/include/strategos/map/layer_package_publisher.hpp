#pragma once

#include "strategos/map/layer_package_preflight.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace strategos::map {

inline constexpr std::string_view kStgLayerCatalogPackagePath = "layers.stglayer";

class LayerPackageInputSource {
public:
    virtual ~LayerPackageInputSource() = default;
    [[nodiscard]] virtual LayerPayloadStream* Open(MapLayerKind kind) noexcept = 0;
    virtual void Close(LayerPayloadStream& stream) noexcept = 0;
};

/**
 * Transactional package sink. Begin creates isolated staging state; CommitAtomically
 * must publish the complete staged package as one atomic replacement. Abort must
 * leave the previously published package untouched.
 */
class LayerPackageTransactionSink {
public:
    virtual ~LayerPackageTransactionSink() = default;
    [[nodiscard]] virtual bool Begin() noexcept = 0;
    [[nodiscard]] virtual bool BeginFile(std::string_view safe_relative_path) noexcept = 0;
    [[nodiscard]] virtual bool WriteFileChunk(std::span<const std::byte> bytes) noexcept = 0;
    [[nodiscard]] virtual bool EndFile() noexcept = 0;
    virtual void CancelFile() noexcept = 0;
    [[nodiscard]] virtual bool CommitAtomically() noexcept = 0;
    virtual void Abort() noexcept = 0;
};

enum class LayerPackagePublishCode : std::uint8_t {
    kPublished = 0,
    kInvalidCatalog,
    kInvalidLimits,
    kRequiredLayerUnavailable,
    kRequiredLayerReadFailed,
    kInvalidReadResult,
    kLayerSizeLimitExceeded,
    kHashFailure,
    kSinkFailure,
    kCatalogSerializationFailed
};

struct LayerPackagePublishResult final {
    LayerPackagePublishCode code = LayerPackagePublishCode::kInvalidCatalog;
    MapLayerKind failed_layer = MapLayerKind::Province;
    std::uint8_t layers_published = 0;
    std::uint64_t payload_bytes_published = 0;
    [[nodiscard]] constexpr bool ok() const noexcept { return code == LayerPackagePublishCode::kPublished; }
};

/**
 * Streams payloads into a staging package with fixed 8 KiB working memory, computes
 * their SHA-256 digests, writes the catalog last, then requests atomic publication.
 * Missing or unreadable optional layers are omitted; required-layer failures abort.
 */
[[nodiscard]] LayerPackagePublishResult PublishLayerPackage(
    StgLayerCatalog catalog,
    std::span<const MapLayerDataFormatSupport> supported_formats,
    std::span<const LayerPayloadLimit> limits,
    LayerPackageInputSource& source,
    LayerPackageTransactionSink& sink);

}  // namespace strategos::map
