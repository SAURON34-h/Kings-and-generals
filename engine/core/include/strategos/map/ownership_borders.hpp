#pragma once

#include "strategos/map/province_map.hpp"

#include <cstdint>
#include <vector>

namespace strategos::map {

enum class BorderKind : std::uint8_t {
    kUnclaimedFrontier = 0,
    kInternational = 1
};

struct OwnershipBorder final {
    ProvinceId first_province = 0;
    ProvinceId second_province = 0;
    CountryId first_owner = 0;
    CountryId second_owner = 0;
    BorderKind kind = BorderKind::kUnclaimedFrontier;
};

/**
 * Builds one record for each adjacent province pair with different owners.
 * The output is sorted by province IDs and can be rebuilt after ownership
 * changes. Geometry/rendering code decides how to draw the shared boundary.
 */
[[nodiscard]] std::vector<OwnershipBorder> BuildOwnershipBorders(
    const ProvinceMap& map);

}  // namespace strategos::map
