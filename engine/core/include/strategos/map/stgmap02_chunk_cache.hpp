#pragma once

#include "strategos/map/stgmap02_chunk_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace strategos::map {

/**
 * Thread-safe byte-bounded cache for decoded STGCHK02 CPU payloads.
 *
 * Returned shared pointers are leases: an entry is evictable only when the
 * cache owns the sole reference. The budget accounts vector capacities, not
 * allocator bookkeeping, renderer memory, or process RSS.
 */
class StgMap02ChunkCache final {
public:
    using ChunkPtr = std::shared_ptr<const StgMap02ChunkData>;

    struct Stats final {
        std::size_t entries = 0;
        std::size_t resident_bytes = 0;
        std::size_t budget_bytes = 0;
        std::uint64_t hits = 0;
        std::uint64_t misses = 0;
        std::uint64_t evictions = 0;
        std::size_t peak_resident_bytes = 0;
    };

    explicit StgMap02ChunkCache(std::size_t budget_bytes) noexcept;

    [[nodiscard]] Stats GetStats() const noexcept;
    [[nodiscard]] bool Insert(std::uint32_t chunk_index, StgMap02ChunkData chunk);
    [[nodiscard]] ChunkPtr Get(std::uint32_t chunk_index);
    [[nodiscard]] bool Contains(std::uint32_t chunk_index) const noexcept;
    [[nodiscard]] bool Erase(std::uint32_t chunk_index);
    void ClearUnleased() noexcept;

    [[nodiscard]] std::size_t resident_bytes() const noexcept;
    [[nodiscard]] std::size_t budget_bytes() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;

    [[nodiscard]] static std::size_t PayloadBytes(
        const StgMap02ChunkData& chunk) noexcept;

private:
    struct Entry final {
        ChunkPtr chunk;
        std::size_t bytes = 0;
        std::uint64_t last_use = 0;
    };

    bool MakeRoom(std::size_t required, std::uint32_t protected_index) noexcept;

    const std::size_t budget_bytes_;
    mutable std::mutex mutex_;
    std::unordered_map<std::uint32_t, Entry> entries_;
    std::size_t resident_bytes_ = 0;
    std::size_t peak_resident_bytes_ = 0;
    std::uint64_t clock_ = 0;
    std::uint64_t hits_ = 0;
    std::uint64_t misses_ = 0;
    std::uint64_t evictions_ = 0;
};

}  // namespace strategos::map
