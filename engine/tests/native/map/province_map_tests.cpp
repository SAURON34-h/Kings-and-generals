#include "strategos/map/province_map.hpp"

#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

namespace {

using strategos::map::MapValidationCode;
using strategos::map::ProvinceId;
using strategos::map::ProvinceMap;
using strategos::map::ProvinceRecord;

[[nodiscard]] bool Expect(
    const bool condition,
    const std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        return false;
    }
    return true;
}

[[nodiscard]] bool TestValidMapLoadsAndQueries() {
    constexpr ProvinceRecord provinces[] = {
        {0, 1, 0, 1, 2, 0},
        {1, 1, 1, 2, 1, 0},
        {2, 2, 3, 1, 3, 0}
    };
    constexpr ProvinceId adjacency[] = {1, 0, 2, 1};

    ProvinceMap map;
    const auto result = map.Load(provinces, adjacency);

    return Expect(result.ok(), "valid map should load") &&
           Expect(map.province_count() == 3, "province count should be three") &&
           Expect(map.FindProvince(1) != nullptr, "province one should exist") &&
           Expect(map.FindProvince(3) == nullptr, "unknown province should not exist") &&
           Expect(map.AreAdjacent(0, 1), "province zero should neighbour one") &&
           Expect(!map.AreAdjacent(0, 2), "province zero should not neighbour two") &&
           Expect(map.Neighbours(1).size() == 2, "province one should have two neighbours");
}

[[nodiscard]] bool TestRejectsAsymmetricAdjacency() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {1};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == MapValidationCode::kAsymmetricAdjacency,
        "asymmetric adjacency should be rejected");
}

[[nodiscard]] bool TestRejectsUnsortedNeighbours() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 2, 0, 0},
        {1, 0, 2, 1, 0, 0},
        {2, 0, 3, 1, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {2, 1, 0, 0};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == MapValidationCode::kNeighboursNotSortedUnique,
        "unsorted neighbours should be rejected");
}

[[nodiscard]] bool TestFailedLoadPreservesExistingMap() {
    constexpr ProvinceRecord valid_provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 1, 0, 0}
    };
    constexpr ProvinceId valid_adjacency[] = {1, 0};

    constexpr ProvinceRecord invalid_provinces[] = {
        {0, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 0}
    };
    constexpr ProvinceId invalid_adjacency[] = {1};

    ProvinceMap map;
    const auto initial = map.Load(valid_provinces, valid_adjacency);
    if (!Expect(initial.ok(), "initial valid map should load")) {
        return false;
    }

    const auto rejected = map.Load(invalid_provinces, invalid_adjacency);

    return Expect(!rejected.ok(), "invalid replacement should fail") &&
           Expect(map.province_count() == 2, "old map should remain available") &&
           Expect(map.AreAdjacent(0, 1), "old adjacency should remain intact");
}

[[nodiscard]] bool TestRejectsOutOfRangeNeighbour() {
    constexpr ProvinceRecord provinces[] = {
        {0, 0, 0, 1, 0, 0}
    };
    constexpr ProvinceId adjacency[] = {4};

    const auto result = ProvinceMap::Validate(provinces, adjacency);
    return Expect(
        result.code == MapValidationCode::kNeighbourIdOutOfRange,
        "out-of-range neighbour should be rejected");
}

}  // namespace

int main() {
    const bool passed =
        TestValidMapLoadsAndQueries() &&
        TestRejectsAsymmetricAdjacency() &&
        TestRejectsUnsortedNeighbours() &&
        TestFailedLoadPreservesExistingMap() &&
        TestRejectsOutOfRangeNeighbour();

    if (!passed) {
        return EXIT_FAILURE;
    }

    std::cout << "All Strategos Maximum core tests passed.\n";
    return EXIT_SUCCESS;
}
