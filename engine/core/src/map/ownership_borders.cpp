#include "strategos/map/ownership_borders.hpp"

namespace strategos::map {

std::vector<OwnershipBorder> BuildOwnershipBorders(const ProvinceMap& map) {
    std::vector<OwnershipBorder> borders;

    for (std::size_t index = 0; index < map.province_count(); ++index) {
        const auto province_id = static_cast<ProvinceId>(index);
        const ProvinceRecord* province = map.FindProvince(province_id);
        if (province == nullptr) {
            continue;
        }

        for (const ProvinceId neighbour_id : map.Neighbours(province_id)) {
            if (neighbour_id <= province_id) {
                continue;
            }

            const ProvinceRecord* neighbour = map.FindProvince(neighbour_id);
            if (neighbour == nullptr || neighbour->owner_id == province->owner_id) {
                continue;
            }

            const BorderKind kind =
                province->owner_id == 0 || neighbour->owner_id == 0
                    ? BorderKind::kUnclaimedFrontier
                    : BorderKind::kInternational;

            borders.push_back({
                province_id,
                neighbour_id,
                province->owner_id,
                neighbour->owner_id,
                kind
            });
        }
    }

    return borders;
}

}  // namespace strategos::map
