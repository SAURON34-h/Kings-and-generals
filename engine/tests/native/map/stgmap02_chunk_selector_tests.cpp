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
std::uint32_t FindInterior(const StgMap02Manifest& m,std::uint8_t lod) {
    for(std::uint32_t i=0;i<m.chunks.size();++i) {
        const auto& c=m.chunks[i];
        if(c.lod!=lod) continue;
        bool complete=true;
        for(std::int32_t dy=-1;dy<=1&&complete;++dy)
            for(std::int32_t dx=-1;dx<=1;++dx)
                if(Find(m,lod,c.grid_x+dx,c.grid_y+dy)==UINT32_MAX) {
                    complete=false;
                    break;
                }
        if(complete) return i;
    }
    return UINT32_MAX;
}
MapWorldBounds InteriorQuery(const StgMap02Chunk& c) {
    const double pad_x=(static_cast<double>(c.max_x)-c.min_x)*0.01;
    const double pad_y=(static_cast<double>(c.max_y)-c.min_y)*0.01;
    const double cx=(static_cast<double>(c.min_x)+c.max_x)*0.5;
    const double cy=(static_cast<double>(c.min_y)+c.max_y)*0.5;
    return {cx-pad_x,cy-pad_y,cx+pad_x,cy+pad_y};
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
    const auto interior0=FindInterior(manifest,0);
    if(!Check(interior0!=UINT32_MAX,"LOD0 interior chunk exists")) return false;
    const auto centre=InteriorQuery(manifest.chunks[interior0]);
    if(!Check(selector.SelectVisibleChunks(centre,0,out,false) &&
        out.size()==1 && out[0]==interior0,"unpadded query returns only its intersecting cell")) return false;
    if(!Check(selector.SelectVisibleChunks(centre,0,out,true) && out.size()==9 &&
        std::find(out.begin(),out.end(),interior0)!=out.end(),
        "one-cell margin returns the 3x3 neighbourhood")) return false;
    for(auto index:out) if(!Check(manifest.chunks[index].lod==0,"LOD0 query excludes other LODs")) return false;
    std::uint32_t interior1=UINT32_MAX;
    for(std::uint32_t i=0;i<manifest.chunks.size();++i)
        if(manifest.chunks[i].lod==1) { interior1=i; break; }
    if(!Check(interior1!=UINT32_MAX,"LOD1 chunk exists")) return false;
    const auto lod1=InteriorQuery(manifest.chunks[interior1]);
    if(!Check(selector.SelectVisibleChunks(lod1,1,out,false) &&
        out.size()==1 && out.front()==interior1,"LOD1 uses its own coarser grid")) return false;
    std::int32_t min_grid_x=INT32_MAX,min_grid_y=INT32_MAX;
    for(const auto& chunk:manifest.chunks) if(chunk.lod==0) {
        min_grid_x=std::min(min_grid_x,chunk.grid_x);
        min_grid_y=std::min(min_grid_y,chunk.grid_y);
    }
    std::uint32_t corner=UINT32_MAX;
    for(std::uint32_t i=0;i<manifest.chunks.size();++i) {
        const auto& c=manifest.chunks[i];
        if(c.lod==0 && (c.grid_x==min_grid_x || c.grid_y==min_grid_y)) {
            corner=i; break;
        }
    }
    if(!Check(corner!=UINT32_MAX,"LOD0 boundary chunk exists")) return false;
    const auto corner_query=InteriorQuery(manifest.chunks[corner]);
    std::vector<std::uint32_t> unpadded;
    if(!Check(selector.SelectVisibleChunks(corner_query,0,unpadded,false) &&
        unpadded.size()==1 && unpadded.front()==corner,
        "boundary query selects its intersecting chunk")) return false;
    if(!Check(selector.SelectVisibleChunks(corner_query,0,out,true) &&
        std::find(out.begin(),out.end(),corner)!=out.end() && out.size()>=unpadded.size(),
        "safety margin clips to available map chunks")) return false;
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
