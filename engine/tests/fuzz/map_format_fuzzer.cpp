#include "strategos/map/map_layer_catalog_reader.hpp"
#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgtop02_topology_reader.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace {
using namespace strategos::map;

std::uint32_t U32(std::span<const std::byte> bytes, std::size_t offset) noexcept {
    if (offset > bytes.size() || bytes.size() - offset < 4U) return 0U;
    return std::to_integer<std::uint32_t>(bytes[offset]) |
        (std::to_integer<std::uint32_t>(bytes[offset + 1U]) << 8U) |
        (std::to_integer<std::uint32_t>(bytes[offset + 2U]) << 16U) |
        (std::to_integer<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

float F32(std::span<const std::byte> bytes, std::size_t offset) noexcept {
    return std::bit_cast<float>(U32(bytes, offset));
}

std::uint32_t Crc32(std::span<const std::byte> bytes) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const auto value : bytes) {
        crc ^= std::to_integer<std::uint8_t>(value);
        for (unsigned bit = 0; bit < 8U; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

void FuzzManifestAndTopology(std::span<const std::byte> bytes) {
    StgMap02Manifest manifest;
    (void)StgMap02ManifestReader::Read(bytes, manifest);
    const std::uint32_t expected = bytes.size() >= 20U ? U32(bytes, 16U) : 400U;
    StgTop02Topology topology;
    (void)StgTop02TopologyReader::Read(bytes, expected, topology);
}

void FuzzCatalog(std::span<const std::byte> bytes) {
    constexpr std::array<MapLayerDataFormatSupport, kMapLayerCount> support{{
        {MapLayerKind::Province, 2U, 0U},
        {MapLayerKind::Topology, 1U, 0U},
        {MapLayerKind::Elevation, 1U, 0U},
        {MapLayerKind::Terrain, 1U, 0U},
        {MapLayerKind::Political, 1U, 0U}
    }};
    StgLayerCatalog catalog;
    (void)StgLayerCatalogReader::Read(bytes, support, catalog);
}

void FuzzChunk(std::span<const std::byte> bytes) {
    if (bytes.size() < 48U || bytes.size() > 64U * 1024U * 1024U) return;
    StgMap02Manifest manifest;
    manifest.province_count = 1'000'000U;
    manifest.world_min_x = static_cast<double>(F32(bytes, 20U));
    manifest.world_min_y = static_cast<double>(F32(bytes, 24U));
    manifest.world_max_x = static_cast<double>(F32(bytes, 28U));
    manifest.world_max_y = static_cast<double>(F32(bytes, 32U));
    for (std::uint32_t id = 0; id < 256U; ++id) {
        manifest.terrains.push_back(StgMap02Terrain{
            static_cast<std::uint16_t>(id), 100U, 0, 0U, 0x808080FFU
        });
    }
    StgMap02Chunk expected;
    expected.lod = std::to_integer<std::uint8_t>(bytes[10U]);
    expected.grid_x = std::bit_cast<std::int32_t>(U32(bytes, 12U));
    expected.grid_y = std::bit_cast<std::int32_t>(U32(bytes, 16U));
    expected.min_x = F32(bytes, 20U);
    expected.min_y = F32(bytes, 24U);
    expected.max_x = F32(bytes, 28U);
    expected.max_y = F32(bytes, 32U);
    expected.encoded_bytes = static_cast<std::uint32_t>(bytes.size());
    expected.decoded_bytes = static_cast<std::uint32_t>(bytes.size());
    expected.crc32 = Crc32(bytes);
    manifest.chunks.push_back(std::move(expected));
    StgMap02ChunkData chunk;
    (void)StgMap02ChunkReader::Read(bytes, manifest, 0U, chunk);
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(data), size);
    FuzzManifestAndTopology(bytes);
    FuzzCatalog(bytes);
    FuzzChunk(bytes);
    return 0;
}
