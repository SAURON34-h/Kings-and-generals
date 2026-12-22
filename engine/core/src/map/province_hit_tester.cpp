#include "strategos/map/province_hit_tester.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
namespace strategos::map {
namespace {
bool OnSegment(const MapPoint& p, const MapPoint& a, const MapPoint& b) noexcept {
    constexpr float eps = 1.0e-6F;
    const float cross = (p.x-a.x)*(b.y-a.y) - (p.y-a.y)*(b.x-a.x);
    const float scale = std::max({1.0F, std::abs(b.x-a.x), std::abs(b.y-a.y)});
    return std::abs(cross) <= eps*scale &&
        p.x >= std::min(a.x,b.x)-eps && p.x <= std::max(a.x,b.x)+eps &&
        p.y >= std::min(a.y,b.y)-eps && p.y <= std::max(a.y,b.y)+eps;
}
bool Contains(std::span<const MapPoint> ring, const MapPoint& p) noexcept {
    bool inside = false;
    for (std::size_t i=0,j=ring.size()-1; i<ring.size(); j=i++) {
        const auto& a=ring[j]; const auto& b=ring[i];
        if (OnSegment(p,a,b)) return true;
        if ((a.y>p.y)!=(b.y>p.y)) {
            const float x=a.x+(p.y-a.y)*(b.x-a.x)/(b.y-a.y);
            if (p.x<x) inside=!inside;
        }
    }
    return inside;
}
}
bool ProvinceHitTester::Build(const MapDataset& dataset) {
    if (dataset.province_map().province_count()==0) return false;
    bool first=true; float max_x=0.0F,max_y=0.0F;
    for (std::size_t id=0; id<dataset.province_map().province_count(); ++id)
        for (const auto& ring:dataset.Rings(static_cast<ProvinceId>(id)))
            for (const auto& p:dataset.Vertices(ring)) {
                if (first) { min_x_=max_x=p.x; min_y_=max_y=p.y; first=false; }
                else { min_x_=std::min(min_x_,p.x); min_y_=std::min(min_y_,p.y);
                       max_x=std::max(max_x,p.x); max_y=std::max(max_y,p.y); }
            }
    if (first) return false;
    size_x_=std::max(max_x-min_x_,1.0e-6F);
    size_y_=std::max(max_y-min_y_,1.0e-6F);
    cells_.clear(); cells_.resize(kGridWidth*kGridHeight);
    const auto cell_x=[this](float x) { return std::min(kGridWidth-1,
        static_cast<std::size_t>(std::clamp((x-min_x_)/size_x_,0.0F,1.0F)*
                                 static_cast<float>(kGridWidth))); };
    const auto cell_y=[this](float y) { return std::min(kGridHeight-1,
        static_cast<std::size_t>(std::clamp((y-min_y_)/size_y_,0.0F,1.0F)*
                                 static_cast<float>(kGridHeight))); };
    for (std::size_t id=0; id<dataset.province_map().province_count(); ++id) {
        float x0=std::numeric_limits<float>::max(),y0=x0;
        float x1=std::numeric_limits<float>::lowest(),y1=x1;
        for (const auto& ring:dataset.Rings(static_cast<ProvinceId>(id)))
            for (const auto& p:dataset.Vertices(ring)) {
                x0=std::min(x0,p.x); y0=std::min(y0,p.y);
                x1=std::max(x1,p.x); y1=std::max(y1,p.y);
            }
        if (x0>x1) continue;
        for (std::size_t y=cell_y(y0); y<=cell_y(y1); ++y)
            for (std::size_t x=cell_x(x0); x<=cell_x(x1); ++x)
                cells_[y*kGridWidth+x].push_back(static_cast<ProvinceId>(id));
    }
    for (auto& cell:cells_) {
        std::sort(cell.begin(),cell.end());
        cell.erase(std::unique(cell.begin(),cell.end()),cell.end());
    }
    return true;
}
bool ProvinceHitTester::HitTest(const MapDataset& dataset,float x,float y,
                                ProvinceId& id) const noexcept {
    if (cells_.empty() || !std::isfinite(x) || !std::isfinite(y) ||
        x<min_x_ || y<min_y_ || x>min_x_+size_x_ || y>min_y_+size_y_) return false;
    const auto cx=std::min(kGridWidth-1,static_cast<std::size_t>(
        ((x-min_x_)/size_x_)*static_cast<float>(kGridWidth)));
    const auto cy=std::min(kGridHeight-1,static_cast<std::size_t>(
        ((y-min_y_)/size_y_)*static_cast<float>(kGridHeight)));
    const MapPoint p{x,y};
    for (const ProvinceId candidate:cells_[cy*kGridWidth+cx])
        for (const auto& ring:dataset.Rings(candidate))
            if (Contains(dataset.Vertices(ring),p)) { id=candidate; return true; }
    return false;
}
std::size_t ProvinceHitTester::MemoryBytes() const noexcept {
    std::size_t bytes=cells_.capacity()*sizeof(std::vector<ProvinceId>);
    for (const auto& cell:cells_) bytes+=cell.capacity()*sizeof(ProvinceId);
    return bytes;
}
}
