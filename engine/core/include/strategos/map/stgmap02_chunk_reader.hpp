#pragma once

#include "strategos/map/stgmap02_manifest_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace strategos::map {

struct StgMap02Vertex final {
    float x = 0.0F;
    float y = 0.0F;
};

struct StgMap02Ring final {
    std::uint32_t first_vertex = 0;
    std::uint32_t vertex_count = 0;
    std::uint32_t flags = 0; // bit 0: hole ring
};

struct StgMap02Fragment final {
    std::uint32_t province_id = 0;
    std::uint16_t terrain_id = 0;
    std::uint32_t first_ring = 0;
    std::uint16_t ring_count = 0;
};

struct StgMap02ChunkData final {
    std::uint8_t lod = 0;
    std::int32_t grid_x = 0;
    std::int32_t grid_y = 0;
    float min_x = 0.0F;
    float min_y = 0.0F;
    float max_x = 0.0F;
    float max_y = 0.0F;
    std::vector<StgMap02Fragment> fragments;
    std::vector<StgMap02Ring> rings;
    std::vector<StgMap02Vertex> vertices;
};

enum class StgMap02ChunkCode : std::uint8_t {
    kLoaded = 0,
    kInvalidChunkIndex,
    kInvalidLength,
    kCrcMismatch,
    kSha256Mismatch,
    kInvalidHeader,
    kInvalidFragment,
    kInvalidRing,
    kInvalidVertex
};

struct StgMap02ChunkResult final {
    StgMap02ChunkCode code = StgMap02ChunkCode::kLoaded;
    std::uint32_t element_index = 0;

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == StgMap02ChunkCode::kLoaded;
    }
};

/**
 * Strict, allocation-bounded STGCHK02 reader.
 *
 * The manifest supplies the expected chunk identity, bounds, byte length,
 * CRC/SHA-256 checksums, province directory size and terrain table. Parsing is
 * transactional: destination is unchanged on every failure.
 */
class StgMap02ChunkReader final {
public:
    [[nodiscard]] static StgMap02ChunkResult Read(
        std::span<const std::byte> bytes,
        const StgMap02Manifest& manifest,
        std::uint32_t chunk_index,
        StgMap02ChunkData& destination);
};

}  // namespace strategos::map
