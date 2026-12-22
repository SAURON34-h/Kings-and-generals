#pragma once

#include "strategos/map/map_dataset.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace strategos::map {

enum class MapLoadCode : std::uint8_t {
    kLoaded = 0,
    kInvalidMagic,
    kUnsupportedVersion,
    kTruncatedData,
    kInvalidDataset
};

struct MapLoadResult final {
    MapLoadCode code = MapLoadCode::kLoaded;
    DatasetValidationResult validation{};

    [[nodiscard]] constexpr bool ok() const noexcept {
        return code == MapLoadCode::kLoaded;
    }
};

/**
 * Reads the versioned, little-endian STGMAP01 binary map format from memory.
 * No file I/O or third-party parser is required by the engine core.
 */
class MapBinaryReader final {
public:
    [[nodiscard]] static MapLoadResult Load(
        std::span<const std::byte> bytes,
        MapDataset& destination);
};

}  // namespace strategos::map
