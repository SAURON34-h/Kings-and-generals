#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "strategos/map/sha256.hpp"

namespace strategos::map {

struct StgMap02Terrain final {
    std::uint16_t id = 0;
    std::uint16_t movement_cost = 0;
    std::int16_t elevation = 0;
    std::uint16_t flags = 0;
    std::uint32_t rgba = 0;
};

struct StgMap02Chunk final {
    std::uint8_t lod = 0;
    std::int32_t grid_x = 0;
    std::int32_t grid_y = 0;
    float min_x = 0;
    float min_y = 0;
    float max_x = 0;
    float max_y = 0;
    std::string path;
    std::uint32_t encoded_bytes = 0;
    std::uint32_t decoded_bytes = 0;
    std::uint32_t crc32 = 0;
    Sha256Digest sha256{};
    bool has_sha256 = false;
};

struct StgMap02Manifest final {
    std::uint32_t province_count = 0;
    double world_min_x = 0;
    double world_min_y = 0;
    double world_max_x = 0;
    double world_max_y = 0;
    std::vector<StgMap02Terrain> terrains;
    std::vector<StgMap02Chunk> chunks;
};

enum class StgMap02ManifestCode : std::uint8_t {
    kLoaded = 0,
    kInvalidMagic,
    kUnsupportedVersion,
    kTruncatedData,
    kInvalidHeader,
    kInvalidSectionLayout,
    kInvalidProvinceDirectory,
    kInvalidTerrainTable,
    kInvalidChunkDirectory,
    kInvalidPath
};

struct StgMap02ManifestResult final {
    StgMap02ManifestCode code = StgMap02ManifestCode::kLoaded;
    std::uint32_t element_index = 0;

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == StgMap02ManifestCode::kLoaded;
    }
};

/**
 * Strict, allocation-bounded reader for the STGMAP02 manifest only.
 * Geometry chunks and topology are intentionally loaded by separate readers.
 */
class StgMap02ManifestReader final {
public:
    [[nodiscard]] static StgMap02ManifestResult Read(
        std::span<const std::byte> bytes,
        StgMap02Manifest& destination);
};

}  // namespace strategos::map
