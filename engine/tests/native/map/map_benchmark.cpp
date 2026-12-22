#include "strategos/map/province_map.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

int main() {
    using Clock = std::chrono::steady_clock;
    using strategos::map::ProvinceId;
    using strategos::map::ProvinceMap;
    using strategos::map::ProvinceRecord;

    constexpr std::uint32_t kProvinceCount = 100'000U;
    constexpr std::uint32_t kQueryCount = 1'000'000U;

    std::vector<ProvinceRecord> provinces;
    std::vector<ProvinceId> adjacency;
    provinces.reserve(kProvinceCount);
    adjacency.reserve(static_cast<std::size_t>(kProvinceCount) * 2U);

    for (std::uint32_t id = 0; id < kProvinceCount; ++id) {
        ProvinceRecord province{};
        province.id = id;
        province.owner_id = 1;
        province.adjacency_offset = static_cast<std::uint32_t>(adjacency.size());

        if (id > 0) adjacency.push_back(id - 1);
        if (id + 1 < kProvinceCount) adjacency.push_back(id + 1);

        province.adjacency_count = static_cast<std::uint16_t>(
            adjacency.size() - province.adjacency_offset);
        provinces.push_back(province);
    }

    ProvinceMap map;
    const auto load_start = Clock::now();
    const auto loaded = map.LoadOwned(std::move(provinces), std::move(adjacency));
    const auto load_end = Clock::now();

    if (!loaded.ok()) {
        std::cerr << "Synthetic map failed validation.\n";
        return 1;
    }

    std::uint32_t successful_queries = 0;
    const auto query_start = Clock::now();
    for (std::uint32_t i = 0; i < kQueryCount; ++i) {
        const ProvinceId first = i % (kProvinceCount - 1U);
        successful_queries += map.AreAdjacent(first, first + 1U) ? 1U : 0U;
    }
    const auto query_end = Clock::now();

    const auto load_ms = std::chrono::duration_cast<std::chrono::microseconds>(
        load_end - load_start).count();
    const auto query_ms = std::chrono::duration_cast<std::chrono::microseconds>(
        query_end - query_start).count();

    std::cout << "province_count=" << map.province_count() << '\n'
              << "adjacency_memory_bytes="
              << map.MemoryBytes() << '\n'
              << "load_time_us=" << load_ms << '\n'
              << "query_count=" << kQueryCount << '\n'
              << "successful_queries=" << successful_queries << '\n'
              << "query_time_us=" << query_ms << '\n';

    return successful_queries == kQueryCount ? 0 : 2;
}
