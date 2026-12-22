#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace strategos::map {

using ProvinceId = std::uint32_t;
using CountryId = std::uint32_t;
using TerrainId = std::uint16_t;

/**
 * Compact province metadata.
 *
 * Neighbour IDs are stored in one contiguous array owned by ProvinceMap.
 * adjacency_offset and adjacency_count identify each province's range.
 */
struct ProvinceRecord final {
    ProvinceId id = 0;
    CountryId owner_id = 0;
    std::uint32_t adjacency_offset = 0;
    std::uint16_t adjacency_count = 0;
    TerrainId terrain_id = 0;
    std::uint32_t flags = 0;
};

enum class MapValidationCode : std::uint8_t {
    kValid = 0,
    kEmptyMap,
    kProvinceIdMismatch,
    kAdjacencyRangeOutOfBounds,
    kNeighbourIdOutOfRange,
    kSelfAdjacency,
    kNeighboursNotSortedUnique,
    kAsymmetricAdjacency
};

struct MapValidationResult final {
    MapValidationCode code = MapValidationCode::kValid;
    ProvinceId province_id = 0;
    ProvinceId related_id = 0;

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == MapValidationCode::kValid;
    }
};

/**
 * Validated, compact province adjacency graph.
 *
 * Province IDs are dense and equal to their zero-based record indices.
 * Each adjacency range must be sorted, unique and symmetric.
 */
class ProvinceMap final {
public:
    [[nodiscard]] MapValidationResult Load(
        std::span<const ProvinceRecord> provinces,
        std::span<const ProvinceId> adjacency);
    [[nodiscard]] MapValidationResult LoadOwned(
        std::vector<ProvinceRecord> provinces,
        std::vector<ProvinceId> adjacency);

    void Clear() noexcept;
    [[nodiscard]] std::size_t MemoryBytes() const noexcept;

    [[nodiscard]] std::size_t province_count() const noexcept;
    [[nodiscard]] const ProvinceRecord* FindProvince(ProvinceId id) const noexcept;
    [[nodiscard]] bool SetOwner(ProvinceId id, CountryId owner_id) noexcept;

    [[nodiscard]] std::span<const ProvinceId> Neighbours(
        ProvinceId id) const noexcept;

    [[nodiscard]] bool AreAdjacent(
        ProvinceId first,
        ProvinceId second) const noexcept;

    [[nodiscard]] static MapValidationResult Validate(
        std::span<const ProvinceRecord> provinces,
        std::span<const ProvinceId> adjacency) noexcept;

private:
    std::vector<ProvinceRecord> provinces_;
    std::vector<ProvinceId> adjacency_;
};

}  // namespace strategos::map
