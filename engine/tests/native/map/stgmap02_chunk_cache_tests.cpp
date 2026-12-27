#include "strategos/map/stgmap02_chunk_cache.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <unordered_set>

namespace {
using strategos::map::StgMap02ChunkCache;
using strategos::map::StgMap02ChunkData;
using strategos::map::StgMap02Fragment;
using strategos::map::StgMap02Ring;

bool Check(bool condition, std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

StgMap02ChunkData Chunk(std::size_t vertices) {
    StgMap02ChunkData chunk;
    chunk.fragments.push_back(StgMap02Fragment{0, 1, 0, 1});
    chunk.rings.push_back(StgMap02Ring{0, static_cast<std::uint32_t>(vertices)});
    chunk.vertices.resize(vertices);
    return chunk;
}

bool BoundedLruEviction() {
    const auto bytes = StgMap02ChunkCache::PayloadBytes(Chunk(4));
    StgMap02ChunkCache cache(bytes * 2U);
    if (!Check(cache.Insert(1, Chunk(4)), "first chunk inserted") ||
        !Check(cache.Insert(2, Chunk(4)), "second chunk inserted")) return false;
    if (!Check(cache.Contains(1), "resident entry detected") ||
        !Check(!cache.Contains(99), "missing entry not reported cached")) return false;
    auto first = cache.Get(1);
    first.reset();
    if (!Check(cache.Insert(3, Chunk(4)), "third chunk inserted after LRU eviction") ||
        !Check(!cache.Get(2), "least-recently-used unleased chunk evicted") ||
        !Check(cache.Get(1) != nullptr, "recent chunk retained") ||
        !Check(cache.resident_bytes() <= cache.budget_bytes(), "resident payload stays within budget"))
        return false;
    const auto stats = cache.GetStats();
    return Check(!cache.Contains(2) && cache.Contains(1) && cache.Contains(3),
                 "membership follows eviction") &&
           Check(stats.hits == 2, "cache hit counter") &&
           Check(stats.misses == 1, "cache miss counter") &&
           Check(stats.evictions == 1, "cache eviction counter") &&
           Check(stats.entries == 2, "cache entry count") &&
           Check(stats.resident_bytes == stats.budget_bytes,
                 "cache resident bytes reflect current budget use") &&
           Check(stats.peak_resident_bytes == stats.budget_bytes,
                 "cache high-water mark is bounded");
}

bool LeasesPreventEviction() {
    const auto bytes = StgMap02ChunkCache::PayloadBytes(Chunk(4));
    StgMap02ChunkCache cache(bytes);
    if (!Check(cache.Insert(7, Chunk(4)), "leased fixture inserted")) return false;
    auto lease = cache.Get(7);
    if (!Check(lease != nullptr, "lease acquired") ||
        !Check(!cache.Insert(8, Chunk(4)), "pinned entry is not evicted") ||
        !Check(cache.size() == 1, "failed insertion leaves cache unchanged") ||
        !Check(!cache.Erase(7), "pinned entry cannot be erased")) return false;
    lease.reset();
    return Check(cache.Erase(7), "released entry becomes evictable");
}

bool OversizedAndClear() {
    const auto bytes = StgMap02ChunkCache::PayloadBytes(Chunk(4));
    StgMap02ChunkCache cache(bytes);
    if (!Check(!cache.Insert(1, Chunk(100)), "oversized chunk rejected") ||
        !Check(cache.Insert(2, Chunk(4)), "in-budget chunk inserted")) return false;
    auto lease = cache.Get(2);
    cache.ClearUnleased();
    if (!Check(cache.size() == 1, "clear preserves leased chunk")) return false;
    lease.reset();
    cache.ClearUnleased();
    return Check(cache.size() == 0 && cache.resident_bytes() == 0,
                 "unleased chunk cleared and accounting reset");
}

bool LargeVisibleWorkingSetStaysByteBounded() {
    constexpr std::size_t kVisibleChunks = 64;
    constexpr std::size_t kCapacityChunks = 16;
    const auto chunk_bytes = StgMap02ChunkCache::PayloadBytes(Chunk(4));
    const auto budget = chunk_bytes * kCapacityChunks;
    StgMap02ChunkCache cache(budget);
    std::unordered_set<std::uint32_t> loaded_during_visibility;
    std::size_t loads = 0;

    const auto load_visible = [&](const std::uint32_t begin, const std::uint32_t end) {
        std::unordered_set<std::uint32_t> visible;
        for (auto index = begin; index < end; ++index) visible.insert(index);
        for (auto it = loaded_during_visibility.begin(); it != loaded_during_visibility.end();) {
            if (!visible.contains(*it)) it = loaded_during_visibility.erase(it);
            else ++it;
        }
        for (auto index = begin; index < end; ++index) {
            if (loaded_during_visibility.contains(index)) continue;
            if (cache.Contains(index)) {
                loaded_during_visibility.insert(index);
                continue;
            }
            if (!cache.Insert(index, Chunk(4))) return false;
            loaded_during_visibility.insert(index);
            ++loads;
            if (cache.resident_bytes() > budget) return false;
        }
        return cache.resident_bytes() <= budget &&
               cache.GetStats().peak_resident_bytes <= budget;
    };

    // The 64-chunk viewport is four times larger than the decoded cache.
    if (!Check(load_visible(0, kVisibleChunks), "cold large viewport loads within budget"))
        return false;
    const auto after_cold = cache.GetStats();
    if (!Check(loads == 64, "cold viewport loads each visible chunk once") ||
        !Check(after_cold.evictions == 48, "cold viewport evicts only to the byte budget") ||
        !Check(after_cold.resident_bytes == budget, "cold viewport fills but never exceeds cache")) return false;

    // Twenty repeated camera refreshes with an unchanged viewport must not
    // re-read the 48 visible chunks that were evicted from the cache.
    for (int pass = 0; pass < 20; ++pass) {
        if (!Check(load_visible(0, kVisibleChunks), "stable viewport remains bounded")) return false;
    }
    const auto after_refresh = cache.GetStats();
    if (!Check(loads == 64, "stable viewport performs no reloads") ||
        !Check(after_refresh.evictions == after_cold.evictions,
               "stable viewport causes no additional evictions")) return false;

    // A 32-chunk pan overlap retains its history; only newly visible chunks load.
    if (!Check(load_visible(32, 96), "overlapping pan stays bounded") ||
        !Check(loads == 96, "overlapping pan loads only 32 newly visible chunks")) return false;
    const auto after_pan = cache.GetStats();
    for (int pass = 0; pass < 20; ++pass) {
        if (!Check(load_visible(32, 96), "overlapping viewport refresh stays bounded")) return false;
    }
    const auto after_pan_refresh = cache.GetStats();
    if (!Check(loads == 96, "overlap refresh does not reload evicted visible chunks") ||
        !Check(after_pan_refresh.evictions == after_pan.evictions,
               "overlap refresh does not churn cache")) return false;

    // Once chunks leave the viewport, a later return starts a new visibility
    // interval and permits a fresh load.
    if (!Check(load_visible(96, 128), "pan to a disjoint viewport") ||
        !Check(loads == 128, "new viewport loads its new working set") ||
        !Check(load_visible(0, 32), "return pan remains bounded") ||
        !Check(loads == 160, "re-entered chunks may be loaded again")) return false;

    const auto final = cache.GetStats();
    std::cout << "Large-map cache stress: budget=" << budget
              << " peak=" << final.peak_resident_bytes
              << " loads=" << loads
              << " evictions=" << final.evictions << '\\n';
    return Check(final.peak_resident_bytes <= budget,
                 "large-map peak resident payload stays within configured budget");
}
}  // namespace

int main() {
    if (!BoundedLruEviction() || !LeasesPreventEviction() || !OversizedAndClear() ||
        !LargeVisibleWorkingSetStaysByteBounded())
        return EXIT_FAILURE;
    std::cout << "STGCHK02 bounded chunk cache tests passed.\n";
    return EXIT_SUCCESS;
}
