#include "strategos/map/stgmap02_chunk_cache.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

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
}  // namespace

int main() {
    if (!BoundedLruEviction() || !LeasesPreventEviction() || !OversizedAndClear())
        return EXIT_FAILURE;
    std::cout << "STGCHK02 bounded chunk cache tests passed.\n";
    return EXIT_SUCCESS;
}
