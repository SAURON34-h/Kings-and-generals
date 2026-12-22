#include "strategos/map/province_map.hpp"
#include <chrono>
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
        province.adjacency_count = static_cast<std::uint16_t>(adjacency.size() - province.adjacency_offset);
        provinces.push_back(province);
    }
    ProvinceMap map;
    const auto start = Clock::now();
    const auto loaded = map.LoadOwned(std::move(provinces), std::move(adjacency));
    const auto loaded_at = Clock::now();
    if (!loaded.ok()) return 1;
    std::uint32_t successes = 0;
    const auto query_start = Clock::now();
    for (std::uint32_t i = 0; i < kQueryCount; ++i) {
        const ProvinceId first = i % (kProvinceCount - 1U);
        successes += map.AreAdjacent(first, first + 1U) ? 1U : 0U;
    }
    const auto query_end = Clock::now();
    std::cout << "province_count=" << map.province_count() << '\n'
              << "adjacency_memory_bytes=" << map.MemoryBytes() << '\n'
              << "load_time_us=" << std::chrono::duration_cast<std::chrono::microseconds>(loaded_at-start).count() << '\n'
              << "query_count=" << kQueryCount << '\n'
              << "successful_queries=" << successes << '\n'
              << "query_time_us=" << std::chrono::duration_cast<std::chrono::microseconds>(query_end-query_start).count() << '\n';
    return successes == kQueryCount ? 0 : 2;
}
