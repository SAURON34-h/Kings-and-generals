#include "strategos/map/stgmap02_chunk_selector.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
namespace strategos::map {
namespace {
constexpr double kBoundsTolerance=1.0e-4;
bool FiniteBounds(const MapWorldBounds& b) noexcept {
    return std::isfinite(b.min_x)&&std::isfinite(b.min_y)&&
        std::isfinite(b.max_x)&&std::isfinite(b.max_y)&&
        b.max_x>b.min_x&&b.max_y>b.min_y;
}
bool NearlyEqual(double a,double b,double cell) noexcept {
    return std::abs(a-b)<=std::max(kBoundsTolerance,cell*1.0e-4);
}
}
std::uint64_t StgMap02ChunkSelector::GridKey(
    const std::int32_t x,const std::int32_t y) noexcept {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x))<<32U)|
        static_cast<std::uint32_t>(y);
}
bool StgMap02ChunkSelector::Build(const StgMap02Manifest& manifest) {
    ready_=false;
    if(manifest.province_count==0U||manifest.chunks.empty()||
       !std::isfinite(manifest.world_min_x)||!std::isfinite(manifest.world_min_y)||
       !std::isfinite(manifest.world_max_x)||!std::isfinite(manifest.world_max_y)||
       !(manifest.world_max_x>manifest.world_min_x)||
       !(manifest.world_max_y>manifest.world_min_y)) return false;
    std::array<LodIndex,3> parsed{};
    for(std::size_t i=0;i<manifest.chunks.size();++i) {
        const auto& c=manifest.chunks[i];
        if(c.lod>=parsed.size()||!std::isfinite(c.min_x)||!std::isfinite(c.min_y)||
           !std::isfinite(c.max_x)||!std::isfinite(c.max_y)||
           !(c.max_x>c.min_x)||!(c.max_y>c.min_y)||
           c.min_x<manifest.world_min_x-kBoundsTolerance||
           c.min_y<manifest.world_min_y-kBoundsTolerance||
           c.max_x>manifest.world_max_x+kBoundsTolerance||
           c.max_y>manifest.world_max_y+kBoundsTolerance) return false;
        auto& level=parsed[c.lod];
        if(!level.by_grid.emplace(GridKey(c.grid_x,c.grid_y),
                static_cast<std::uint32_t>(i)).second) return false;
        level.cell_width=std::max(level.cell_width,static_cast<double>(c.max_x)-c.min_x);
        level.cell_height=std::max(level.cell_height,static_cast<double>(c.max_y)-c.min_y);
        if(!level.populated) {
            level.min_grid_x=level.max_grid_x=c.grid_x;
            level.min_grid_y=level.max_grid_y=c.grid_y;
            level.populated=true;
        } else {
            level.min_grid_x=std::min(level.min_grid_x,c.grid_x);
            level.min_grid_y=std::min(level.min_grid_y,c.grid_y);
            level.max_grid_x=std::max(level.max_grid_x,c.grid_x);
            level.max_grid_y=std::max(level.max_grid_y,c.grid_y);
        }
    }
    for(const auto& level:parsed) {
        if(!level.populated) continue;
        for(const auto& [key,index]:level.by_grid) {
            (void)key;
            const auto& c=manifest.chunks[index];
            const double x0=manifest.world_min_x+static_cast<double>(c.grid_x)*level.cell_width;
            const double y0=manifest.world_min_y+static_cast<double>(c.grid_y)*level.cell_height;
            const double x1=std::min(manifest.world_max_x,x0+level.cell_width);
            const double y1=std::min(manifest.world_max_y,y0+level.cell_height);
            if(!NearlyEqual(c.min_x,x0,level.cell_width)||
               !NearlyEqual(c.min_y,y0,level.cell_height)||
               !NearlyEqual(c.max_x,x1,level.cell_width)||
               !NearlyEqual(c.max_y,y1,level.cell_height)) return false;
        }
    }
    levels_=std::move(parsed);
    world_min_x_=manifest.world_min_x; world_min_y_=manifest.world_min_y;
    world_max_x_=manifest.world_max_x; world_max_y_=manifest.world_max_y;
    ready_=true;
    return true;
}
bool StgMap02ChunkSelector::SelectVisibleChunks(
    const MapWorldBounds& bounds,const std::uint8_t lod,
    std::vector<std::uint32_t>& destination,const bool safety) const {
    if(!ready_||lod>=levels_.size()||!FiniteBounds(bounds)) return false;
    const auto& level=levels_[lod];
    if(!level.populated) { destination.clear(); return true; }
    const double x0=std::max(bounds.min_x,world_min_x_);
    const double y0=std::max(bounds.min_y,world_min_y_);
    const double x1=std::min(bounds.max_x,world_max_x_);
    const double y1=std::min(bounds.max_y,world_max_y_);
    if(x1<=x0||y1<=y0) { destination.clear(); return true; }
    std::int64_t gx0=static_cast<std::int64_t>(std::floor((x0-world_min_x_)/level.cell_width));
    std::int64_t gy0=static_cast<std::int64_t>(std::floor((y0-world_min_y_)/level.cell_height));
    std::int64_t gx1=static_cast<std::int64_t>(std::floor((x1-world_min_x_)/level.cell_width));
    std::int64_t gy1=static_cast<std::int64_t>(std::floor((y1-world_min_y_)/level.cell_height));
    if(safety) { --gx0; --gy0; ++gx1; ++gy1; }
    gx0=std::max(gx0,static_cast<std::int64_t>(level.min_grid_x));
    gy0=std::max(gy0,static_cast<std::int64_t>(level.min_grid_y));
    gx1=std::min(gx1,static_cast<std::int64_t>(level.max_grid_x));
    gy1=std::min(gy1,static_cast<std::int64_t>(level.max_grid_y));
    if(gx1<gx0||gy1<gy0) { destination.clear(); return true; }

    std::vector<std::uint32_t> selected;
    const auto width=static_cast<std::uint64_t>(gx1-gx0+1);
    const auto height=static_cast<std::uint64_t>(gy1-gy0+1);
    const auto grid_probes=width*height;
    const auto scan_limit=std::max<std::uint64_t>(
        256U,static_cast<std::uint64_t>(level.by_grid.size())*4U);
    if(grid_probes>scan_limit) {
        // A sparse/malicious manifest may have enormous grid-coordinate gaps.
        // Fall back to a bounded directory scan instead of iterating empty cells.
        for(const auto& [key,index]:level.by_grid) {
            const auto x=static_cast<std::int32_t>(static_cast<std::uint32_t>(key>>32U));
            const auto y=static_cast<std::int32_t>(static_cast<std::uint32_t>(key));
            if(x>=gx0&&x<=gx1&&y>=gy0&&y<=gy1) selected.push_back(index);
        }
    } else {
        for(std::int64_t y=gy0;y<=gy1;++y)
            for(std::int64_t x=gx0;x<=gx1;++x) {
                const auto found=level.by_grid.find(GridKey(
                    static_cast<std::int32_t>(x),static_cast<std::int32_t>(y)));
                if(found!=level.by_grid.end()) selected.push_back(found->second);
            }
    }
    std::sort(selected.begin(),selected.end());
    destination.swap(selected);
    return true;
}
std::size_t StgMap02ChunkSelector::MemoryBytes() const noexcept {
    std::size_t bytes=0;
    for(const auto& level:levels_)
        bytes+=level.by_grid.bucket_count()*sizeof(void*)+
            level.by_grid.size()*(sizeof(std::uint64_t)+sizeof(std::uint32_t));
    return bytes;
}
}  // namespace strategos::map
