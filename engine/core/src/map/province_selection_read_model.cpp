#include "strategos/map/province_selection_read_model.hpp"

#include <utility>

namespace strategos::map {

ProvinceSelectionReadModelResult BuildProvinceSelectionReadModel(
    const ProvinceMap& province_map,
    const std::string_view era_map_id,
    const std::uint32_t era_map_revision,
    const ProvinceId province_id,
    ProvinceSelectionReadModel& destination) {
    if (era_map_id.empty() || era_map_id.size() > 128U || era_map_revision == 0U) {
        return {ProvinceSelectionReadModelCode::kInvalidMapIdentity};
    }
    for (const unsigned char c : era_map_id) {
        if (c < 0x20U || c == 0x7FU) {
            return {ProvinceSelectionReadModelCode::kInvalidMapIdentity};
        }
    }

    if (province_map.FindProvince(province_id) == nullptr) {
        return {ProvinceSelectionReadModelCode::kProvinceNotFound};
    }

    ProvinceSelectionReadModel parsed;
    parsed.era_map_id.assign(era_map_id);
    parsed.era_map_revision = era_map_revision;
    parsed.province_id = province_id;
    const auto neighbours = province_map.Neighbours(province_id);
    parsed.neighbour_ids.assign(neighbours.begin(), neighbours.end());
    destination = std::move(parsed);
    return {};
}

}  // namespace strategos::map
