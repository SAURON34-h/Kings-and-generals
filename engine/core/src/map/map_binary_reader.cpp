#include "strategos/map/map_binary_reader.hpp"

#include <bit>
#include <cstring>
#include <limits>
#include <vector>
#include <utility>

namespace strategos::map {
namespace {

class ByteReader final {
public:
    explicit ByteReader(const std::span<const std::byte> bytes) : bytes_(bytes) {}

    [[nodiscard]] bool ReadU16(std::uint16_t& value) noexcept {
        std::uint32_t raw = 0;
        if (!ReadUnsigned(raw, 2)) return false;
        value = static_cast<std::uint16_t>(raw);
        return true;
    }

    [[nodiscard]] bool ReadU32(std::uint32_t& value) noexcept {
        return ReadUnsigned(value, 4);
    }

    [[nodiscard]] bool ReadI16(std::int16_t& value) noexcept {
        std::uint16_t raw = 0;
        if (!ReadU16(raw)) return false;
        value = std::bit_cast<std::int16_t>(raw);
        return true;
    }

    [[nodiscard]] bool ReadFloat(float& value) noexcept {
        std::uint32_t raw = 0;
        if (!ReadU32(raw)) return false;
        value = std::bit_cast<float>(raw);
        return true;
    }

    [[nodiscard]] bool ReadMagic() noexcept {
        constexpr char kMagic[] = "STGMAP01";
        if (remaining() < sizeof(kMagic) - 1) return false;
        const bool matches = std::memcmp(
            bytes_.data() + offset_, kMagic, sizeof(kMagic) - 1) == 0;
        if (matches) offset_ += sizeof(kMagic) - 1;
        return matches;
    }

    [[nodiscard]] std::size_t remaining() const noexcept {
        return bytes_.size() - offset_;
    }

private:
    template <typename T>
    [[nodiscard]] bool ReadUnsigned(T& value, const std::size_t count) noexcept {
        if (remaining() < count) return false;
        std::uint64_t result = 0;
        for (std::size_t i = 0; i < count; ++i) {
            result |= static_cast<std::uint64_t>(
                std::to_integer<std::uint8_t>(bytes_[offset_ + i])) << (i * 8U);
        }
        offset_ += count;
        value = static_cast<T>(result);
        return true;
    }

    std::span<const std::byte> bytes_;
    std::size_t offset_ = 0;
};

constexpr std::uint32_t kMaxElements = 4'000'000U;

}  // namespace

MapLoadResult MapBinaryReader::Load(
    const std::span<const std::byte> bytes,
    MapDataset& destination) {
    ByteReader reader(bytes);
    if (!reader.ReadMagic()) {
        return {MapLoadCode::kInvalidMagic, {}};
    }

    std::uint16_t version = 0;
    std::uint16_t reserved = 0;
    if (!reader.ReadU16(version) || !reader.ReadU16(reserved)) {
        return {MapLoadCode::kTruncatedData, {}};
    }
    if (version != 1) {
        return {MapLoadCode::kUnsupportedVersion, {}};
    }

    std::uint32_t province_count = 0;
    std::uint32_t adjacency_count = 0;
    std::uint32_t terrain_count = 0;
    std::uint32_t shape_count = 0;
    std::uint32_t ring_count = 0;
    std::uint32_t vertex_count = 0;

    if (!reader.ReadU32(province_count) ||
        !reader.ReadU32(adjacency_count) ||
        !reader.ReadU32(terrain_count) ||
        !reader.ReadU32(shape_count) ||
        !reader.ReadU32(ring_count) ||
        !reader.ReadU32(vertex_count)) {
        return {MapLoadCode::kTruncatedData, {}};
    }

    if (province_count == 0 ||
        province_count > kMaxElements ||
        adjacency_count > kMaxElements ||
        terrain_count == 0 ||
        terrain_count > std::numeric_limits<TerrainId>::max() + 1U ||
        shape_count > kMaxElements ||
        ring_count > kMaxElements ||
        vertex_count > kMaxElements) {
        return {MapLoadCode::kInvalidDataset, {}};
    }

    // Preflight the complete payload before allocating from untrusted header counts.
    constexpr std::uint64_t kProvinceBytes = 20U;
    constexpr std::uint64_t kTerrainBytes = 12U;
    constexpr std::uint64_t kShapeBytes = 12U;
    constexpr std::uint64_t kRingBytes = 12U;
    constexpr std::uint64_t kVertexBytes = 8U;
    const std::uint64_t expected_payload_bytes =
        static_cast<std::uint64_t>(province_count) * kProvinceBytes +
        static_cast<std::uint64_t>(adjacency_count) * sizeof(ProvinceId) +
        static_cast<std::uint64_t>(terrain_count) * kTerrainBytes +
        static_cast<std::uint64_t>(shape_count) * kShapeBytes +
        static_cast<std::uint64_t>(ring_count) * kRingBytes +
        static_cast<std::uint64_t>(vertex_count) * kVertexBytes;
    if (expected_payload_bytes != reader.remaining()) {
        return {
            expected_payload_bytes > reader.remaining()
                ? MapLoadCode::kTruncatedData
                : MapLoadCode::kInvalidDataset,
            {}
        };
    }

    std::vector<ProvinceRecord> provinces(province_count);
    std::vector<ProvinceId> adjacency(adjacency_count);
    std::vector<TerrainDefinition> terrains(terrain_count);
    std::vector<ProvinceShape> shapes(shape_count);
    std::vector<PolygonRing> rings(ring_count);
    std::vector<MapPoint> vertices(vertex_count);

    for (auto& province : provinces) {
        if (!reader.ReadU32(province.id) ||
            !reader.ReadU32(province.owner_id) ||
            !reader.ReadU32(province.adjacency_offset) ||
            !reader.ReadU16(province.adjacency_count) ||
            !reader.ReadU16(province.terrain_id) ||
            !reader.ReadU32(province.flags)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    for (auto& neighbour : adjacency) {
        if (!reader.ReadU32(neighbour)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    for (auto& terrain : terrains) {
        if (!reader.ReadU16(terrain.id) ||
            !reader.ReadU16(terrain.movement_cost) ||
            !reader.ReadI16(terrain.elevation) ||
            !reader.ReadU16(terrain.flags) ||
            !reader.ReadU32(terrain.rgba)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    for (auto& shape : shapes) {
        if (!reader.ReadU32(shape.province_id) ||
            !reader.ReadU32(shape.ring_offset) ||
            !reader.ReadU16(shape.ring_count) ||
            !reader.ReadU16(shape.flags)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    for (auto& ring : rings) {
        if (!reader.ReadU32(ring.vertex_offset) ||
            !reader.ReadU32(ring.vertex_count) ||
            !reader.ReadU32(ring.flags)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    for (auto& vertex : vertices) {
        if (!reader.ReadFloat(vertex.x) || !reader.ReadFloat(vertex.y)) {
            return {MapLoadCode::kTruncatedData, {}};
        }
    }

    if (reader.remaining() != 0) {
        return {MapLoadCode::kInvalidDataset, {}};
    }

    const DatasetValidationResult validation = destination.LoadOwned(
        std::move(provinces), std::move(adjacency), std::move(terrains),
        std::move(shapes), std::move(rings), std::move(vertices));
    if (!validation.ok()) {
        return {MapLoadCode::kInvalidDataset, validation};
    }
    return {};
}

}  // namespace strategos::map
