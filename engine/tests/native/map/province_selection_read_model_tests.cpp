#include "strategos/map/province_selection_read_model.hpp"

#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {
using namespace strategos::map;

bool Expect(bool value, std::string_view message) {
    if (!value) std::cerr << "FAILED: " << message << '\n';
    return value;
}

bool TestBuildsStableUiIndependentSelectionContext() {
    const std::vector<ProvinceRecord> provinces{
        {0, 99, 0, 2, 7, 0},
        {1, 42, 2, 1, 8, 0},
        {2, 42, 3, 1, 9, 0}
    };
    const std::vector<ProvinceId> adjacency{1, 2, 0, 0};
    ProvinceMap map;
    if (!Expect(map.Load(provinces, adjacency).ok(), "fixture map should load")) return false;

    ProvinceSelectionReadModel model;
    const auto result = BuildProvinceSelectionReadModel(map, "organic-400-v1", 3, 0, model);
    return Expect(result.ok(), "known province selection should build") &&
           Expect(model.era_map_id == "organic-400-v1", "era-map identity should be copied") &&
           Expect(model.era_map_revision == 3, "era-map revision should be copied") &&
           Expect(model.province_id == 0, "selected province ID should be copied") &&
           Expect(model.neighbour_ids == std::vector<ProvinceId>({1, 2}),
                  "neighbours should be exposed in stable sorted order");
}

bool TestFailurePreservesPreviousReadModel() {
    const std::vector<ProvinceRecord> provinces{{0, 0, 0, 0, 0, 0}};
    ProvinceMap map;
    if (!Expect(map.Load(provinces, std::span<const ProvinceId>{}).ok(),
                "single-province map should load")) return false;

    ProvinceSelectionReadModel model;
    model.era_map_id = "previous";
    model.era_map_revision = 9;
    model.province_id = 17;
    model.neighbour_ids = {4, 5};

    const auto missing = BuildProvinceSelectionReadModel(map, "organic-400-v1", 1, 1, model);
    if (!Expect(missing.code == ProvinceSelectionReadModelCode::kProvinceNotFound,
                "unknown province should be rejected")) return false;
    if (!Expect(model.era_map_id == "previous" && model.era_map_revision == 9 &&
                model.province_id == 17 && model.neighbour_ids == std::vector<ProvinceId>({4, 5}),
                "failed build must preserve previous destination")) return false;

    const auto bad_identity = BuildProvinceSelectionReadModel(map, "bad\nidentity", 1, 0, model);
    return Expect(bad_identity.code == ProvinceSelectionReadModelCode::kInvalidMapIdentity,
                  "control characters in map identity should be rejected") &&
           Expect(model.era_map_id == "previous", "identity rejection must preserve destination");
}
}

int main() {
    return TestBuildsStableUiIndependentSelectionContext() &&
           TestFailurePreservesPreviousReadModel() ? 0 : 1;
}
