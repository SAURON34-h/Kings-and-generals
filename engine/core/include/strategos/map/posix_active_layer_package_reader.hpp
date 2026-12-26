#pragma once

#include "strategos/map/layer_package_preflight.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace strategos::map {

enum class PosixActivePackageCode : std::uint8_t {
    kReady = 0,
    kInvalidPointer,
    kPackageUnavailable,
    kCatalogUnavailable,
    kCatalogRejected,
    kPayloadPreflightFailed
};

class PosixGenerationLease;

struct PosixActivePackageResult final {
    PosixActivePackageCode code = PosixActivePackageCode::kPackageUnavailable;
    std::string generation_id;
    LayerPackagePreflightResult preflight;
    // Keeps the immutable generation alive while the caller retains this result.
    std::shared_ptr<PosixGenerationLease> reader_lease;
    [[nodiscard]] constexpr bool ready() const noexcept { return code == PosixActivePackageCode::kReady; }
};

/** Safe, descriptor-relative payload source rooted at one immutable package generation. */
class PosixLayerPayloadSource final : public LayerPayloadSource {
public:
    explicit PosixLayerPayloadSource(const std::filesystem::path& package_directory) noexcept;
    ~PosixLayerPayloadSource() override;

    PosixLayerPayloadSource(const PosixLayerPayloadSource&) = delete;
    PosixLayerPayloadSource& operator=(const PosixLayerPayloadSource&) = delete;

    [[nodiscard]] LayerPayloadStream* Open(std::string_view safe_relative_path) noexcept override;
    void Close(LayerPayloadStream& stream) noexcept override;

private:
    explicit PosixLayerPayloadSource(int owned_package_directory_fd) noexcept;
    int package_directory_fd_ = -1;
    friend PosixActivePackageResult ReadActiveLayerPackage(
        const std::filesystem::path&,
        std::span<const MapLayerDataFormatSupport>,
        std::span<const LayerPayloadLimit>,
        StgLayerCatalog&);
};

/**
 * Reclaim every inactive generation whose reader lease can be exclusively acquired.
 * Returns false on filesystem/locking errors; unknown legacy generations without a
 * lease file are retained conservatively. The active generation is never removed.
 */
[[nodiscard]] bool CollectUnusedLayerPackageGenerations(
    const std::filesystem::path& package_root, std::size_t& removed_generations);

/**
 * Resolve active.stglayer without following symlinks, parse the bounded catalog,
 * and verify every payload digest before publishing the catalog to destination.
 * destination is unchanged unless the complete required package is ready. Keep the
 * returned result (or its reader_lease) alive while using that generation; releasing
 * the lease permits inactive-generation collection.
 */
[[nodiscard]] PosixActivePackageResult ReadActiveLayerPackage(
    const std::filesystem::path& package_root,
    std::span<const MapLayerDataFormatSupport> supported_formats,
    std::span<const LayerPayloadLimit> limits,
    StgLayerCatalog& destination);

}  // namespace strategos::map
