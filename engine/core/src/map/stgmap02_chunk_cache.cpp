#include "strategos/map/stgmap02_chunk_cache.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace strategos::map {

StgMap02ChunkCache::StgMap02ChunkCache(const std::size_t budget_bytes) noexcept
    : budget_bytes_(budget_bytes) {}

std::size_t StgMap02ChunkCache::PayloadBytes(
    const StgMap02ChunkData& chunk) noexcept {
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    const auto add = [](const std::size_t total, const std::size_t count,
                        const std::size_t width) noexcept {
        constexpr auto limit = std::numeric_limits<std::size_t>::max();
        if (count != 0U && width > (limit - total) / count) return limit;
        return total + count * width;
    };
    std::size_t total = 0;
    total = add(total, chunk.fragments.capacity(), sizeof(StgMap02Fragment));
    total = add(total, chunk.rings.capacity(), sizeof(StgMap02Ring));
    total = add(total, chunk.vertices.capacity(), sizeof(StgMap02Vertex));
    return total > max ? max : total;
}

bool StgMap02ChunkCache::MakeRoom(
    const std::size_t required, const std::uint32_t protected_index) noexcept {
    while (required > budget_bytes_ - resident_bytes_) {
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->first == protected_index || it->second.chunk.use_count() != 1) continue;
            if (victim == entries_.end() ||
                it->second.last_use < victim->second.last_use) victim = it;
        }
        if (victim == entries_.end()) return false;
        resident_bytes_ -= victim->second.bytes;
        entries_.erase(victim);
        ++evictions_;
    }
    return true;
}

bool StgMap02ChunkCache::Insert(
    const std::uint32_t chunk_index, StgMap02ChunkData chunk) {
    const std::size_t bytes = PayloadBytes(chunk);
    if (bytes > budget_bytes_) return false;
    auto value = std::make_shared<const StgMap02ChunkData>(std::move(chunk));
    std::lock_guard lock(mutex_);

    const auto existing = entries_.find(chunk_index);
    if (existing != entries_.end()) {
        if (existing->second.chunk.use_count() != 1) return false;
        resident_bytes_ -= existing->second.bytes;
        entries_.erase(existing);
    }
    if (!MakeRoom(bytes, chunk_index)) return false;

    ++clock_;
    entries_.emplace(chunk_index, Entry{std::move(value), bytes, clock_});
    resident_bytes_ += bytes;
    peak_resident_bytes_ = std::max(peak_resident_bytes_, resident_bytes_);
    return true;
}

StgMap02ChunkCache::ChunkPtr StgMap02ChunkCache::Get(
    const std::uint32_t chunk_index) {
    std::lock_guard lock(mutex_);
    const auto found = entries_.find(chunk_index);
    if (found == entries_.end()) {
        ++misses_;
        return {};
    }
    ++hits_;
    ++clock_;
    found->second.last_use = clock_;
    return found->second.chunk;
}

bool StgMap02ChunkCache::Contains(const std::uint32_t chunk_index) const noexcept {
    std::lock_guard lock(mutex_);
    return entries_.find(chunk_index) != entries_.end();
}

bool StgMap02ChunkCache::Erase(const std::uint32_t chunk_index) {
    std::lock_guard lock(mutex_);
    const auto found = entries_.find(chunk_index);
    if (found == entries_.end() || found->second.chunk.use_count() != 1) return false;
    resident_bytes_ -= found->second.bytes;
    entries_.erase(found);
    return true;
}

void StgMap02ChunkCache::ClearUnleased() noexcept {
    std::lock_guard lock(mutex_);
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.chunk.use_count() == 1) {
            resident_bytes_ -= it->second.bytes;
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }
}

StgMap02ChunkCache::Stats StgMap02ChunkCache::GetStats() const noexcept {
    std::lock_guard lock(mutex_);
    return Stats{entries_.size(), resident_bytes_, budget_bytes_,
                 hits_, misses_, evictions_, peak_resident_bytes_};
}

std::size_t StgMap02ChunkCache::resident_bytes() const noexcept {
    std::lock_guard lock(mutex_);
    return resident_bytes_;
}

std::size_t StgMap02ChunkCache::budget_bytes() const noexcept {
    return budget_bytes_;
}

std::size_t StgMap02ChunkCache::size() const noexcept {
    std::lock_guard lock(mutex_);
    return entries_.size();
}

}  // namespace strategos::map
