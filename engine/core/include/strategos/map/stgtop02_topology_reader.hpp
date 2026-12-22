#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace strategos::map {

struct StgTop02Edge final {
    std::uint32_t from = 0;
    std::uint32_t to = 0;
    std::uint8_t type = 0;
    std::uint8_t flags = 0;
    std::uint16_t cost_modifier = 100;
};

struct StgTop02Topology final {
    std::uint32_t province_count = 0;
    std::vector<StgTop02Edge> edges;
};

enum class StgTop02Code : std::uint8_t {
    kLoaded = 0,
    kInvalidMagic,
    kUnsupportedVersion,
    kTruncatedData,
    kInvalidHeader,
    kInvalidLength,
    kCrcMismatch,
    kInvalidEdge
};

struct StgTop02Result final {
    StgTop02Code code = StgTop02Code::kLoaded;
    std::uint32_t edge_index = 0;
    [[nodiscard]] constexpr bool ok() const noexcept { return code == StgTop02Code::kLoaded; }
};

/** Strict reader for topology.stgt. expected_province_count comes from the STGMAP02 manifest. */
class StgTop02TopologyReader final {
public:
    [[nodiscard]] static StgTop02Result Read(
        std::span<const std::byte> bytes,
        std::uint32_t expected_province_count,
        StgTop02Topology& destination);
};

}  // namespace strategos::map
