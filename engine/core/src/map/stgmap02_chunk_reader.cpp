#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace strategos::map {
namespace {

constexpr std::size_t kHeaderBytes = 48;
constexpr std::size_t kFragmentBytes = 20;
constexpr std::size_t kRingBytes = 12;
constexpr std::size_t kVertexBytes = 8;
constexpr std::size_t kMaxChunkBytes = 64U * 1024U * 1024U;
constexpr std::uint32_t kMaxFragments = 1'000'000U;
constexpr std::uint32_t kMaxRings = 2'000'000U;
constexpr std::uint32_t kMaxVertices = 8'000'000U;
constexpr float kBoundsTolerance = 1.0e-5F;

class Reader final {
public:
    explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}

    bool U8(std::uint8_t& out) noexcept { return Unsigned(out, 1U); }
    bool U16(std::uint16_t& out) noexcept { return Unsigned(out, 2U); }
    bool U32(std::uint32_t& out) noexcept { return Unsigned(out, 4U); }
    bool I32(std::int32_t& out) noexcept {
        std::uint32_t raw = 0;
        if (!U32(raw)) return false;
        out = std::bit_cast<std::int32_t>(raw);
        return true;
    }
    bool F32(float& out) noexcept {
        std::uint32_t raw = 0;
        if (!U32(raw)) return false;
        out = std::bit_cast<float>(raw);
        return true;
    }
    bool Magic(const char* expected, std::size_t count) noexcept {
        if (offset_ > bytes_.size() || bytes_.size() - offset_ < count) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (std::to_integer<std::uint8_t>(bytes_[offset_ + i]) !=
                static_cast<std::uint8_t>(expected[i])) return false;
        }
        offset_ += count;
        return true;
    }

private:
    template <typename T>
    bool Unsigned(T& out, std::size_t count) noexcept {
        if (offset_ > bytes_.size() || bytes_.size() - offset_ < count) return false;
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < count; ++i) {
            value |= static_cast<std::uint64_t>(
                std::to_integer<std::uint8_t>(bytes_[offset_ + i])) << (8U * i);
        }
        offset_ += count;
        out = static_cast<T>(value);
        return true;
    }

    std::span<const std::byte> bytes_;
    std::size_t offset_ = 0;
};

bool AddMul(std::size_t start, std::uint32_t count, std::size_t width,
            std::size_t& result) noexcept {
    if (count != 0U &&
        width > (std::numeric_limits<std::size_t>::max() - start) / count) return false;
    result = start + static_cast<std::size_t>(count) * width;
    return true;
}

std::uint32_t Crc32(std::span<const std::byte> bytes) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::byte raw : bytes) {
        crc ^= std::to_integer<std::uint8_t>(raw);
        for (unsigned bit = 0; bit < 8U; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

bool HasTerrain(const StgMap02Manifest& manifest, std::uint16_t terrain_id) {
    const auto it = std::lower_bound(
        manifest.terrains.begin(), manifest.terrains.end(), terrain_id,
        [](const StgMap02Terrain& terrain, std::uint16_t id) { return terrain.id < id; });
    return it != manifest.terrains.end() && it->id == terrain_id;
}

bool SameBound(float actual, float expected) noexcept {
    return std::isfinite(actual) && std::isfinite(expected) &&
           std::abs(actual - expected) <= kBoundsTolerance;
}

}  // namespace

StgMap02ChunkResult StgMap02ChunkReader::Read(
    const std::span<const std::byte> bytes,
    const StgMap02Manifest& manifest,
    const std::uint32_t chunk_index,
    StgMap02ChunkData& destination) {
    if (chunk_index >= manifest.chunks.size())
        return {StgMap02ChunkCode::kInvalidChunkIndex, chunk_index};

    const StgMap02Chunk& expected = manifest.chunks[chunk_index];
    if (bytes.size() < kHeaderBytes || bytes.size() > kMaxChunkBytes ||
        expected.encoded_bytes != bytes.size() ||
        expected.decoded_bytes != bytes.size()) {
        return {StgMap02ChunkCode::kInvalidLength, 0};
    }
    if (Crc32(bytes) != expected.crc32)
        return {StgMap02ChunkCode::kCrcMismatch, 0};
    if (expected.has_sha256 && !VerifySha256(bytes, expected.sha256))
        return {StgMap02ChunkCode::kSha256Mismatch, 0};

    Reader reader(bytes);
    if (!reader.Magic("STGCHK02", 8U))
        return {StgMap02ChunkCode::kInvalidHeader, 0};

    std::uint16_t version = 0;
    std::uint8_t lod = 0, flags = 0;
    std::int32_t grid_x = 0, grid_y = 0;
    float min_x = 0.0F, min_y = 0.0F, max_x = 0.0F, max_y = 0.0F;
    std::uint32_t fragment_count = 0, ring_count = 0, vertex_count = 0;
    if (!reader.U16(version) || !reader.U8(lod) || !reader.U8(flags) ||
        !reader.I32(grid_x) || !reader.I32(grid_y) ||
        !reader.F32(min_x) || !reader.F32(min_y) ||
        !reader.F32(max_x) || !reader.F32(max_y) ||
        !reader.U32(fragment_count) || !reader.U32(ring_count) ||
        !reader.U32(vertex_count)) {
        return {StgMap02ChunkCode::kInvalidHeader, 0};
    }

    if (version != 2U || lod > 2U || flags != 0U ||
        lod != expected.lod || grid_x != expected.grid_x || grid_y != expected.grid_y ||
        !SameBound(min_x, expected.min_x) || !SameBound(min_y, expected.min_y) ||
        !SameBound(max_x, expected.max_x) || !SameBound(max_y, expected.max_y) ||
        !(max_x > min_x) || !(max_y > min_y) ||
        min_x < static_cast<float>(manifest.world_min_x) - kBoundsTolerance ||
        min_y < static_cast<float>(manifest.world_min_y) - kBoundsTolerance ||
        max_x > static_cast<float>(manifest.world_max_x) + kBoundsTolerance ||
        max_y > static_cast<float>(manifest.world_max_y) + kBoundsTolerance ||
        fragment_count == 0U || fragment_count > kMaxFragments ||
        ring_count == 0U || ring_count > kMaxRings ||
        vertex_count == 0U || vertex_count > kMaxVertices) {
        return {StgMap02ChunkCode::kInvalidHeader, 0};
    }

    std::size_t fragment_end = 0, ring_end = 0, vertex_end = 0;
    if (!AddMul(kHeaderBytes, fragment_count, kFragmentBytes, fragment_end) ||
        !AddMul(fragment_end, ring_count, kRingBytes, ring_end) ||
        !AddMul(ring_end, vertex_count, kVertexBytes, vertex_end) ||
        vertex_end != bytes.size()) {
        return {StgMap02ChunkCode::kInvalidLength, 0};
    }

    StgMap02ChunkData parsed;
    parsed.lod = lod;
    parsed.grid_x = grid_x;
    parsed.grid_y = grid_y;
    parsed.min_x = min_x;
    parsed.min_y = min_y;
    parsed.max_x = max_x;
    parsed.max_y = max_y;
    parsed.fragments.reserve(fragment_count);
    parsed.rings.reserve(ring_count);
    parsed.vertices.reserve(vertex_count);

    Reader records(bytes.subspan(kHeaderBytes));
    std::uint32_t next_ring = 0;
    std::uint32_t previous_province = 0;
    for (std::uint32_t i = 0; i < fragment_count; ++i) {
        StgMap02Fragment fragment;
        std::uint16_t flags16 = 0, reserved16 = 0;
        std::uint32_t reserved32 = 0;
        if (!records.U32(fragment.province_id) || !records.U16(fragment.terrain_id) ||
            !records.U16(flags16) || !records.U32(fragment.first_ring) ||
            !records.U16(fragment.ring_count) || !records.U16(reserved16) ||
            !records.U32(reserved32)) {
            return {StgMap02ChunkCode::kInvalidFragment, i};
        }
        if (fragment.province_id >= manifest.province_count ||
            !HasTerrain(manifest, fragment.terrain_id) || flags16 != 0U ||
            reserved16 != 0U || reserved32 != 0U || fragment.ring_count == 0U ||
            fragment.first_ring != next_ring ||
            fragment.ring_count > ring_count - next_ring ||
            (i != 0U && fragment.province_id < previous_province)) {
            return {StgMap02ChunkCode::kInvalidFragment, i};
        }
        previous_province = fragment.province_id;
        next_ring += fragment.ring_count;
        parsed.fragments.push_back(fragment);
    }
    if (next_ring != ring_count) return {StgMap02ChunkCode::kInvalidFragment, fragment_count};

    std::uint32_t next_vertex = 0;
    for (std::uint32_t i = 0; i < ring_count; ++i) {
        StgMap02Ring ring;
        std::uint32_t ring_flags = 0;
        if (!records.U32(ring.first_vertex) || !records.U32(ring.vertex_count) ||
            !records.U32(ring_flags)) {
            return {StgMap02ChunkCode::kInvalidRing, i};
        }
        if (ring_flags > 1U || ring.vertex_count < 3U ||
            ring.first_vertex != next_vertex ||
            ring.vertex_count > vertex_count - next_vertex) {
            return {StgMap02ChunkCode::kInvalidRing, i};
        }
        next_vertex += ring.vertex_count;
        ring.flags=ring_flags;
        parsed.rings.push_back(ring);
    }
    if (next_vertex != vertex_count) return {StgMap02ChunkCode::kInvalidRing, ring_count};
    for(const auto& fragment:parsed.fragments)
        if(parsed.rings[fragment.first_ring].flags!=0U)
            return {StgMap02ChunkCode::kInvalidRing,fragment.first_ring};

    for (std::uint32_t i = 0; i < vertex_count; ++i) {
        StgMap02Vertex vertex;
        if (!records.F32(vertex.x) || !records.F32(vertex.y) ||
            !std::isfinite(vertex.x) || !std::isfinite(vertex.y) ||
            vertex.x < min_x - kBoundsTolerance || vertex.x > max_x + kBoundsTolerance ||
            vertex.y < min_y - kBoundsTolerance || vertex.y > max_y + kBoundsTolerance) {
            return {StgMap02ChunkCode::kInvalidVertex, i};
        }
        parsed.vertices.push_back(vertex);
    }

    // Validate each serialized ring independently. Point-touching *different*
    // rings are legal, but a ring itself must not contain zero-length edges or
    // collapse to zero signed area.
    for (std::uint32_t ring_index = 0; ring_index < ring_count; ++ring_index) {
        const auto& ring = parsed.rings[ring_index];
        double twice_area = 0.0;
        for (std::uint32_t i = 0; i < ring.vertex_count; ++i) {
            const auto& a = parsed.vertices[ring.first_vertex + i];
            const auto& b = parsed.vertices[
                ring.first_vertex + ((i + 1U) % ring.vertex_count)];
            if (a.x == b.x && a.y == b.y)
                return {StgMap02ChunkCode::kInvalidRing, ring_index};
            twice_area += static_cast<double>(a.x) * b.y -
                          static_cast<double>(b.x) * a.y;
        }
        if (!std::isfinite(twice_area) || twice_area == 0.0)
            return {StgMap02ChunkCode::kInvalidRing, ring_index};
    }

    destination = std::move(parsed);
    return {};
}

}  // namespace strategos::map
