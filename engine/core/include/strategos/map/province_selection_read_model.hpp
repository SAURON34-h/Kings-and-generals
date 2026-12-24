#pragma once

#include "strategos/map/province_map.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace strategos::map {

/**
 * UI-independent, immutable context for a selected province.
 *
 * This deliberately contains only map identity and Province-layer facts.
 * Ownership, population, economy and other mutable scenario state belong to
 * their own systems and must be joined by (era_map_id, province_id).
 */
struct ProvinceSelectionReadModel final {
    std::string era_map_id;
    std::uint32_t era_map_revision = 0;
    ProvinceId province_id = 0;
    std::vector<ProvinceId> neighbour_ids;
};

enum class ProvinceSelectionReadModelCode : std::uint8_t {
    kLoaded = 0,
    kInvalidMapIdentity,
    kProvinceNotFound
};

struct ProvinceSelectionReadModelResult final {
    ProvinceSelectionReadModelCode code = ProvinceSelectionReadModelCode::kLoaded;
    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == ProvinceSelectionReadModelCode::kLoaded;
    }
};

/** Builds a self-contained read model without exposing renderer or Android types. */
[[nodiscard]] ProvinceSelectionReadModelResult BuildProvinceSelectionReadModel(
    const ProvinceMap& province_map,
    std::string_view era_map_id,
    std::uint32_t era_map_revision,
    ProvinceId province_id,
    ProvinceSelectionReadModel& destination);

}  // namespace strategos::map
