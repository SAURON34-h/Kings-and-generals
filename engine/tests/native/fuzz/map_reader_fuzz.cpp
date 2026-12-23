#include "strategos/map/map_layer_catalog_reader.hpp"
#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgtop02_topology_reader.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace {
strategos::map::StgMap02Manifest seed_manifest;
bool has_seed_manifest=false;

std::vector<std::byte> ReadBoundedFile(const char* path) {
    if(path==nullptr||*path=='\0')return {};
    std::ifstream stream(path,std::ios::binary);
    if(!stream)return {};
    std::vector<char> raw((std::istreambuf_iterator<char>(stream)),{});
    if(raw.empty()||raw.size()>8U*1024U*1024U)return {};
    std::vector<std::byte> bytes(raw.size());
    std::memcpy(bytes.data(),raw.data(),raw.size());
    return bytes;
}
}  // namespace

extern "C" int LLVMFuzzerInitialize(int*,char***) {
    const auto bytes=ReadBoundedFile(std::getenv("STRATEGOS_FUZZ_MANIFEST"));
    if(!bytes.empty()) {
        has_seed_manifest=strategos::map::StgMap02ManifestReader::Read(bytes,seed_manifest).ok();
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,std::size_t size) {
    using namespace strategos::map;
    const auto bytes=std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(data),size);

    StgMap02Manifest manifest;
    const auto manifest_result=StgMap02ManifestReader::Read(bytes,manifest);
    const std::uint32_t province_count=has_seed_manifest?seed_manifest.province_count:
        (manifest_result.ok()?manifest.province_count:200U);

    StgTop02Topology topology;
    (void)StgTop02TopologyReader::Read(bytes,province_count,topology);

    constexpr MapLayerDataFormatSupport formats[]{
        {MapLayerKind::Province,2,0},
        {MapLayerKind::Topology,2,0},
        {MapLayerKind::Elevation,1,0},
        {MapLayerKind::Terrain,1,0},
        {MapLayerKind::Political,1,0}
    };
    StgLayerCatalog catalog;
    (void)StgLayerCatalogReader::Read(bytes,formats,catalog);

    if(has_seed_manifest&&!seed_manifest.chunks.empty()) {
        StgMap02ChunkData chunk;
        (void)StgMap02ChunkReader::Read(bytes,seed_manifest,0U,chunk);
    }
    return 0;
}
