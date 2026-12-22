#include "strategos/map/province_map.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace strategos::map {

MapValidationResult ProvinceMap::Validate(
    const std::span<const ProvinceRecord> provinces,
    const std::span<const ProvinceId> adjacency) noexcept {
    if (provinces.empty()) {
        return {MapValidationCode::kEmptyMap, 0, 0};
    }

    if (provinces.size() >
        static_cast<std::size_t>(std::numeric_limits<ProvinceId>::max())) {
        return {MapValidationCode::kProvinceIdMismatch, 0, 0};
    }

    for (std::size_t index = 0; index < provinces.size(); ++index) {
        const ProvinceRecord& province = provinces[index];

        if (province.id != static_cast<ProvinceId>(index)) {
            return {
                MapValidationCode::kProvinceIdMismatch,
                province.id,
                static_cast<ProvinceId>(index)
            };
        }

        const std::size_t offset = province.adjacency_offset;
        const std::size_t count = province.adjacency_count;

        if (offset > adjacency.size() || count > adjacency.size() - offset) {
            return {
                MapValidationCode::kAdjacencyRangeOutOfBounds,
                province.id,
                0
            };
        }

        const auto neighbours = adjacency.subspan(offset, count);

        if (!std::is_sorted(neighbours.begin(), neighbours.end()) ||
            std::adjacent_find(neighbours.begin(), neighbours.end()) !=
                neighbours.end()) {
            return {
                MapValidationCode::kNeighboursNotSortedUnique,
                province.id,
                0
            };
        }

        for (const ProvinceId neighbour_id : neighbours) {
            if (neighbour_id >= provinces.size()) {
                return {
                    MapValidationCode::kNeighbourIdOutOfRange,
                    province.id,
                    neighbour_id
                };
            }

            if (neighbour_id == province.id) {
                return {
                    MapValidationCode::kSelfAdjacency,
                    province.id,
                    neighbour_id
                };
            }
        }
    }

    for (const ProvinceRecord& province : provinces) {
        const auto neighbours = adjacency.subspan(
            province.adjacency_offset,
            province.adjacency_count);

        for (const ProvinceId neighbour_id : neighbours) {
            const ProvinceRecord& neighbour = provinces[neighbour_id];
            const auto reverse_neighbours = adjacency.subspan(
                neighbour.adjacency_offset,
                neighbour.adjacency_count);

            if (!std::binary_search(
                    reverse_neighbours.begin(),
                    reverse_neighbours.end(),
                    province.id)) {
                return {
                    MapValidationCode::kAsymmetricAdjacency,
                    province.id,
                    neighbour_id
                };
            }
        }
    }

    return {};
}

MapValidationResult ProvinceMap::Load(
    const std::span<const ProvinceRecord> provinces,
    const std::span<const ProvinceId> adjacency) {
    const MapValidationResult validation = Validate(provinces, adjacency);
    if (!validation.ok()) {
        return validation;
    }

    std::vector<ProvinceRecord> new_provinces(
        provinces.begin(), provinces.end());
    std::vector<ProvinceId> new_adjacency(
        adjacency.begin(), adjacency.end());
    return LoadOwned(std::move(new_provinces), std::move(new_adjacency));
}

MapValidationResult ProvinceMap::LoadOwned(
    std::vector<ProvinceRecord> provinces,
    std::vector<ProvinceId> adjacency) {
    const MapValidationResult validation = Validate(provinces, adjacency);
    if (!validation.ok()) {
        return validation;
    }
    provinces_.swap(provinces);
    adjacency_.swap(adjacency);
    return {};
}

void ProvinceMap::Clear() noexcept {
    provinces_.clear();
    adjacency_.clear();
}

std::size_t ProvinceMap::MemoryBytes() const noexcept {
    return provinces_.capacity() * sizeof(ProvinceRecord) +
           adjacency_.capacity() * sizeof(ProvinceId);
}

std::size_t ProvinceMap::province_count() const noexcept {
    return provinces_.size();
}

const ProvinceRecord* ProvinceMap::FindProvince(
    const ProvinceId id) const noexcept {
    if (id >= provinces_.size()) {
        return nullptr;
    }

    return &provinces_[id];
}

bool ProvinceMap::SetOwner(
    const ProvinceId id,
    const CountryId owner_id) noexcept {
    if (id >= provinces_.size()) {
        return false;
    }
    provinces_[id].owner_id = owner_id;
    return true;
}

std::span<const ProvinceId> ProvinceMap::Neighbours(
    const ProvinceId id) const noexcept {
    const ProvinceRecord* province = FindProvince(id);
    if (province == nullptr || province->adjacency_count == 0) {
        return {};
    }

    return std::span<const ProvinceId>(
        adjacency_.data() + province->adjacency_offset,
        province->adjacency_count);
}

bool ProvinceMap::AreAdjacent(
    const ProvinceId first,
    const ProvinceId second) const noexcept {
    const auto neighbours = Neighbours(first);
    return std::binary_search(neighbours.begin(), neighbours.end(), second);
}

}  // namespace strategos::map
