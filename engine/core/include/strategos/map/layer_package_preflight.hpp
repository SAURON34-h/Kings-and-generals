#pragma once

#include "strategos/map/layer_payload_verifier.hpp"
#include "strategos/map/map_layer_catalog_reader.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace strategos::map {
struct LayerPayloadLimit final { MapLayerKind kind=MapLayerKind::Province; std::uint64_t maximum_bytes=0; };
class LayerPayloadSource {
public:
 virtual ~LayerPayloadSource()=default;
 /** Returns a source-owned stream, or nullptr when the relative asset is unavailable. */
 [[nodiscard]] virtual LayerPayloadStream* Open(std::string_view safe_relative_path) noexcept=0;
 /** Releases the source-owned stream returned by Open. */
 virtual void Close(LayerPayloadStream& stream) noexcept=0;
};
enum class LayerPackagePreflightCode : std::uint8_t { kReady=0, kInvalidCatalog, kInvalidLimits, kUnsafePath, kRequiredLayerUnavailable, kRequiredLayerVerificationFailed };
enum class LayerPackageLayerStatus : std::uint8_t { kNotChecked=0, kVerified, kOptionalUnavailable, kOptionalRejected, kRequiredUnavailable, kRequiredRejected };
struct LayerPackageLayerResult final { MapLayerKind kind=MapLayerKind::Province; LayerPackageLayerStatus status=LayerPackageLayerStatus::kNotChecked; LayerPayloadVerificationCode verification_code=LayerPayloadVerificationCode::kVerified; std::uint64_t bytes_verified=0; };
struct LayerPackagePreflightResult final { LayerPackagePreflightCode code=LayerPackagePreflightCode::kInvalidCatalog; std::array<LayerPackageLayerResult,kMapLayerCount> layers{}; std::uint8_t layer_count=0; [[nodiscard]] constexpr bool ready() const noexcept{return code==LayerPackagePreflightCode::kReady;} };
/** Verifies every layer stream before any package layer is activated. Optional failures are isolated. */
[[nodiscard]] LayerPackagePreflightResult PreflightLayerPackage(const StgLayerCatalog& catalog,std::span<const LayerPayloadLimit> limits,LayerPayloadSource& source) noexcept;
}  // namespace strategos::map
