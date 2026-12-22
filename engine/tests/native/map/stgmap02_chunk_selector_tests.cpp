#include "strategos/map/stgmap02_chunk_selector.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <string_view>
#include <vector>
namespace {
using namespace strategos::map;
bool Check(bool ok,std::string_view msg) {
    if(!ok) std::cerr<<"FAILED: "<<msg<<'\n';
    return ok;
}
bool ReadManifest(const std::filesystem::path& root,StgMap02Manifest& out) {
    std::ifstream file(root/"map.stgmap2",std::ios::binary);
    if(!file) return false;
    const std::vector<char> raw{std::istreambuf_iterator<char>{file},
                                std::istreambuf_iterator<char>{}};
    if(raw.empty()) return false;
    return StgMap02ManifestReader::Read(
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(raw.data()),raw.size()),
        out).ok();
}
std::uint32_t Find(const StgMap02Manifest& m,std::uint8_t lod,
                   std::int32_t x,std::int32_t y) {
    for(std::uint32_t i=0;i<m.chunks.size();++i)
        if(m.chunks[i].lod==lod && m.chunks[i].grid_x==x && m.chunks[i].grid_y==y) return i;
    return UINT32_MAX;
}
bool CameraBounds() {
    MapWorldBounds b{7,7,9,9};
    if(!Check(ComputeCameraVisibleBounds(0,0,100,100,1,1,0,0,b),"fit bounds compute")) return false;
    if(!Check(std::abs(b.min_x)<1e-4 && std::abs(b.min_y)<1e-4 &&
              std::abs(b.max_x-100)<1e-3 && std::abs(b.max_y-100)<1e-3,
              "fit camera sees square world")) return false;
    if(!Check(ComputeCameraVisibleBounds(0,0,100,100,1,2,0,0,b),"zoom bounds compute")) return false;
    if(!Check(std::abs(b.min_x-25)<1e-3 && std::abs(b.min_y-25)<1e-3 &&
              std::abs(b.max_x-75)<1e-3 && std::abs(b.max_y-75)<1e-3,
              "2x zoom sees central half")) return false;
    if(!Check(ComputeCameraVisibleBounds(0,0,100,50,1,1,0,0,b),"letterbox bounds compute")) return false;
    if(!Check(std::abs(b.min_x)<1e-3 && std::abs(b.max_x-100)<1e-3 &&
              std::abs(b.min_y+25)<1e-3 && std::abs(b.max_y-75)<1e-3,
              "letterbox expands visible world bounds")) return false;
    const auto old=b;
    return Check(!ComputeCameraVisibleBounds(0,0,100,50,0,1,0,0,b) &&
        b.min_x==old.min_x && b.max_y==old.max_y,"invalid camera input preserves destination");
}
bool ChunkQueries(const std::filesystem::path& root) {
    StgMap02Manifest manifest;
    if(!Check(ReadManifest(root,manifest),"manifest loaded")) return false;
    StgMap02ChunkSelector selector;
    if(!Check(selector.Build(manifest),"grid selector built")) return false;
    std::vector<std::uint32_t> out{999999};
    const MapWorldBounds centre{21.1,21.1,21.9,21.9};
    if(!Check(selector.SelectVisibleChunks(centre,0,out,false) &&
        out.size()==1 && out[0]==Find(manifest,0,2,2),"unpadded query returns intersecting cell")) return false;
    if(!Check(selector.SelectVisibleChunks(centre,0,out,true) && out.size()==9 &&
        std::find(out.begin(),out.end(),Find(manifest,0,2,2))!=out.end(),
        "one-cell margin returns 3x3 neighbourhood")) return false;
    for(auto index:out) if(!Check(manifest.chunks[index].lod==0,"LOD0 query excludes other LODs")) return false;
    const MapWorldBounds lod1{41.1,41.1,41.9,41.9};
    if(!Check(selector.SelectVisibleChunks(lod1,1,out,true) && out.size()==9,
              "LOD1 uses its own coarser grid")) return false;
    const MapWorldBounds edge{0.1,0.1,0.5,0.5};
    if(!Check(selector.SelectVisibleChunks(edge,0,out,true) && out.size()==4,
              "safety margin clips at world edge")) return false;
    const MapWorldBounds outside{120,120,130,130};
    if(!Check(selector.SelectVisibleChunks(outside,0,out,true) && out.empty(),
              "outside camera returns empty set")) return false;
    out={12345};
    const MapWorldBounds invalid{1,1,1,2};
    if(!Check(!selector.SelectVisibleChunks(invalid,0,out,true) &&
        out.size()==1 && out[0]==12345,"invalid query preserves previous output")) return false;
    if(!Check(!selector.SelectVisibleChunks(centre,3,out,true),"unsupported LOD rejected")) return false;
    StgMap02Manifest duplicate=manifest;
    duplicate.chunks.push_back(duplicate.chunks.front());
    StgMap02ChunkSelector bad;
    return Check(!bad.Build(duplicate),"duplicate chunk grid coordinate rejected");
}
}
int main(int argc,char** argv) {
    if(argc!=2) return EXIT_FAILURE;
    if(!CameraBounds() || !ChunkQueries(argv[1])) return EXIT_FAILURE;
    std::cout<<"STGMAP02 camera bounds and visible chunk selection tests passed.\n";
    return EXIT_SUCCESS;
}
