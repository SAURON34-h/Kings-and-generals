#include "map_renderer.hpp"
#include "strategos/map/map_camera.hpp"
#include <cmath>
#include <utility>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <numeric>
#include <span>
#include <vector>

namespace strategos::android {
namespace {

constexpr char kVertexShader[] = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPosition;
layout(location = 1) in float aElevation;
layout(location = 2) in vec4 aColor;

uniform vec2 uMapMin;
uniform vec2 uMapSize;
uniform vec2 uMapCorrection;
uniform float uCameraZoom;
uniform vec2 uCameraPan;

out vec4 vColor;
out float vShade;

void main() {
    vec2 normalizedPosition = (aPosition - uMapMin) / uMapSize;
    vec2 clipPosition = normalizedPosition * 2.0 - 1.0;

    clipPosition *= uMapCorrection;
    // Geographic latitude increases northward and clip-space Y increases upward.
    // Elevation affects shading only; shared province boundaries must stay coincident.
    clipPosition = clipPosition * uCameraZoom + uCameraPan;

    gl_Position = vec4(clipPosition, 0.0, 1.0);
    vColor = aColor;
    vShade = clamp(0.88 + normalizedPosition.y * 0.10 +
                   aElevation * 0.012, 0.65, 1.15);
}
)";

constexpr char kFragmentShader[] = R"(#version 300 es
precision mediump float;
in vec4 vColor;
in float vShade;
uniform float uBoundaryFactor;
out vec4 fragmentColor;

void main() {
    fragmentColor = vec4(vColor.rgb * vShade * uBoundaryFactor, vColor.a);
}
)";

[[nodiscard]] GLuint CompileShader(const GLenum type, const char* source) noexcept {
    const GLuint shader = glCreateShader(type);
    if (shader == 0) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}


constexpr float kChunkEpsilon = 1.0e-6F;

[[nodiscard]] float ChunkCross(
    const strategos::map::MapPoint& a,
    const strategos::map::MapPoint& b,
    const strategos::map::MapPoint& c) noexcept {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

[[nodiscard]] float ChunkSignedArea(
    const std::span<const strategos::map::MapPoint> points) noexcept {
    float area = 0.0F;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& a = points[i];
        const auto& b = points[(i + 1U) % points.size()];
        area += a.x * b.y - b.x * a.y;
    }
    return area * 0.5F;
}

[[nodiscard]] bool ChunkPointInTriangle(
    const strategos::map::MapPoint& point,
    const strategos::map::MapPoint& a,
    const strategos::map::MapPoint& b,
    const strategos::map::MapPoint& c,
    const float orientation) noexcept {
    return ChunkCross(a, b, point) * orientation >= -kChunkEpsilon &&
           ChunkCross(b, c, point) * orientation >= -kChunkEpsilon &&
           ChunkCross(c, a, point) * orientation >= -kChunkEpsilon;
}

[[nodiscard]] bool IsChunkPartitionEdge(
    const strategos::map::StgMap02ChunkData& chunk,
    const strategos::map::StgMap02Vertex& a,
    const strategos::map::StgMap02Vertex& b) noexcept {
    const float span_x=std::max(chunk.max_x-chunk.min_x,1.0F);
    const float span_y=std::max(chunk.max_y-chunk.min_y,1.0F);
    const float ex=std::max(1.0e-6F,span_x*1.0e-6F);
    const float ey=std::max(1.0e-6F,span_y*1.0e-6F);
    const bool vertical=std::abs(a.x-b.x)<=ex &&
        (std::abs(a.x-chunk.min_x)<=ex || std::abs(a.x-chunk.max_x)<=ex);
    const bool horizontal=std::abs(a.y-b.y)<=ey &&
        (std::abs(a.y-chunk.min_y)<=ey || std::abs(a.y-chunk.max_y)<=ey);
    return vertical || horizontal;
}

[[nodiscard]] bool PointInStgMap02Ring(
    const strategos::map::StgMap02ChunkData& chunk,
    const strategos::map::StgMap02Ring& ring, float x, float y) noexcept {
    if (ring.vertex_count < 3U || static_cast<std::uint64_t>(ring.first_vertex)+ring.vertex_count>chunk.vertices.size()) return false;
    bool inside=false;
    for(std::uint32_t i=0,j=ring.vertex_count-1U;i<ring.vertex_count;j=i++) {
        const auto& a=chunk.vertices[ring.first_vertex+i];
        const auto& b=chunk.vertices[ring.first_vertex+j];
        const float cross=(x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);
        const float dot=(x-a.x)*(b.x-a.x)+(y-a.y)*(b.y-a.y);
        const float len2=(b.x-a.x)*(b.x-a.x)+(b.y-a.y)*(b.y-a.y);
        if(std::abs(cross)<=1.0e-6F && dot>=-1.0e-6F && dot<=len2+1.0e-6F) return true;
        if(((a.y>y)!=(b.y>y)) && x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x) inside=!inside;
    }
    return inside;
}

struct IndexedMapPoint { strategos::map::MapPoint point; std::uint32_t index; };
[[nodiscard]] float RingArea(const std::vector<IndexedMapPoint>& ring) {
 float area=0;for(std::size_t i=0;i<ring.size();++i){const auto&a=ring[i].point;const auto&b=ring[(i+1)%ring.size()].point;area+=a.x*b.y-b.x*a.y;}return area*.5F;
}
[[nodiscard]] bool PointInRing(const strategos::map::MapPoint&p,const std::vector<IndexedMapPoint>&r) {
 bool in=false;for(std::size_t i=0,j=r.size()-1;i<r.size();j=i++){const auto&a=r[i].point;const auto&b=r[j].point;if(((a.y>p.y)!=(b.y>p.y))&&p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x)in=!in;}return in;
}
[[nodiscard]] bool SamePoint(const strategos::map::MapPoint&a,const strategos::map::MapPoint&b) {
 return std::abs(a.x-b.x)<=kChunkEpsilon&&std::abs(a.y-b.y)<=kChunkEpsilon;
}
[[nodiscard]] bool SegmentsCross(const strategos::map::MapPoint&a,const strategos::map::MapPoint&b,const strategos::map::MapPoint&c,const strategos::map::MapPoint&d) {
 const float x=ChunkCross(a,b,c),y=ChunkCross(a,b,d),z=ChunkCross(c,d,a),w=ChunkCross(c,d,b);
 return ((x>kChunkEpsilon&&y< -kChunkEpsilon)||(x< -kChunkEpsilon&&y>kChunkEpsilon))&&((z>kChunkEpsilon&&w< -kChunkEpsilon)||(z< -kChunkEpsilon&&w>kChunkEpsilon));
}
void NormalizeRing(std::vector<IndexedMapPoint>& ring) {
 if(ring.size()>1&&SamePoint(ring.front().point,ring.back().point))ring.pop_back();
 bool changed=true;
 while(changed&&ring.size()>=3) {
  changed=false;
  for(std::size_t i=0;i<ring.size();++i) {
   const auto p=(i+ring.size()-1)%ring.size(),q=(i+1)%ring.size();
   const auto&a=ring[p].point;const auto&b=ring[i].point;const auto&c=ring[q].point;
   if(SamePoint(a,b)||SamePoint(b,c)) {
    ring.erase(ring.begin()+static_cast<std::ptrdiff_t>(i));changed=true;break;
   }
   const float abx=b.x-a.x,aby=b.y-a.y,bcx=c.x-b.x,bcy=c.y-b.y;
   const float scale=std::max(1.0F,std::hypot(abx,aby)+std::hypot(bcx,bcy));
   const float tolerance=kChunkEpsilon*scale;
   const float cross=abx*bcy-aby*bcx;
   const float dot=abx*bcx+aby*bcy;
   if(std::abs(cross)<=tolerance&&dot>=-tolerance) {
    ring.erase(ring.begin()+static_cast<std::ptrdiff_t>(i));changed=true;break;
   }
  }
 }
}
[[nodiscard]] bool DiagonalInside(const std::vector<IndexedMapPoint>& poly,
                                  std::size_t previous,std::size_t next) {
 const auto&a=poly[previous].point;const auto&b=poly[next].point;
 for(std::size_t i=0;i<poly.size();++i) {
  const auto j=(i+1)%poly.size();
  if(i==previous||j==previous||i==next||j==next)continue;
  const auto&c=poly[i].point;const auto&d=poly[j].point;
  if(SamePoint(c,a)||SamePoint(d,a)||SamePoint(c,b)||SamePoint(d,b))continue;
  if(SegmentsCross(a,b,c,d))return false;
 }
 const strategos::map::MapPoint midpoint{(a.x+b.x)*0.5F,(a.y+b.y)*0.5F};
 return PointInRing(midpoint,poly);
}
[[nodiscard]] bool BridgeHole(std::vector<IndexedMapPoint>&poly,const std::vector<IndexedMapPoint>&hole,
 const std::vector<IndexedMapPoint>&outer,const std::vector<std::vector<IndexedMapPoint>>&all_holes) {
 if(hole.size()<3||poly.size()<3)return false;
 std::size_t hi=0;for(std::size_t i=1;i<hole.size();++i)if(hole[i].point.x>hole[hi].point.x||(hole[i].point.x==hole[hi].point.x&&hole[i].point.y<hole[hi].point.y))hi=i;
 const auto H=hole[hi].point;std::size_t best=poly.size();float best_d=std::numeric_limits<float>::max();
 for(std::size_t oi=0;oi<poly.size();++oi){const auto O=poly[oi].point;if(SamePoint(H,O))continue;bool blocked=false;
  for(std::size_t e=0;e<poly.size();++e){const auto A=poly[e].point,B=poly[(e+1)%poly.size()].point;if(SamePoint(A,O)||SamePoint(B,O))continue;if(SegmentsCross(H,O,A,B)){blocked=true;break;}}
  if(blocked)continue;
  for(const auto&r:all_holes){for(std::size_t e=0;e<r.size();++e){const auto A=r[e].point,B=r[(e+1)%r.size()].point;if(SamePoint(A,H)||SamePoint(B,H))continue;if(SegmentsCross(H,O,A,B)){blocked=true;break;}}if(blocked)break;}
  if(blocked)continue;strategos::map::MapPoint mid{(H.x+O.x)*.5F,(H.y+O.y)*.5F};if(!PointInRing(mid,outer))continue;
  bool in_hole=false;for(const auto&r:all_holes)if(PointInRing(mid,r)){in_hole=true;break;}if(in_hole)continue;
  const float dx=H.x-O.x,dy=H.y-O.y,d=dx*dx+dy*dy;if(d<best_d){best_d=d;best=oi;}
 }
 if(best==poly.size())return false;
 std::vector<IndexedMapPoint> merged;merged.reserve(poly.size()+hole.size()+2);
 merged.insert(merged.end(),poly.begin(),poly.begin()+static_cast<std::ptrdiff_t>(best+1));
 merged.push_back(hole[hi]);for(std::size_t k=1;k<hole.size();++k)merged.push_back(hole[(hi+k)%hole.size()]);
 merged.push_back(hole[hi]);merged.push_back(poly[best]);
 merged.insert(merged.end(),poly.begin()+static_cast<std::ptrdiff_t>(best+1),poly.end());poly=std::move(merged);return true;
}
[[nodiscard]] bool StrictTrianglePoint(const strategos::map::MapPoint&p,const strategos::map::MapPoint&a,const strategos::map::MapPoint&b,const strategos::map::MapPoint&c) {
 return ChunkCross(a,b,p)>kChunkEpsilon&&ChunkCross(b,c,p)>kChunkEpsilon&&ChunkCross(c,a,p)>kChunkEpsilon;
}
[[nodiscard]] bool TriangulateStgMap02Polygon(std::vector<IndexedMapPoint> outer,std::vector<std::vector<IndexedMapPoint>> holes,std::vector<std::uint32_t>&out) {
 NormalizeRing(outer);
 for(auto&h:holes)NormalizeRing(h);
 if(outer.size()<3)return false;
 for(const auto&h:holes)if(h.size()<3)return false;
 if(RingArea(outer)<0)std::reverse(outer.begin(),outer.end());
 for(auto&h:holes)if(RingArea(h)>0)std::reverse(h.begin(),h.end());
 auto poly=outer;for(const auto&h:holes)if(!BridgeHole(poly,h,outer,holes))return false;
 std::size_t n=poly.size();unsigned stalled=0;
 while(n>3){bool ear=false;for(std::size_t i=0;i<n;++i){const auto p=(i+n-1)%n,q=(i+1)%n;const auto&a=poly[p].point;const auto&b=poly[i].point;const auto&c=poly[q].point;if(ChunkCross(a,b,c)<=kChunkEpsilon)continue;
  if(!DiagonalInside(poly,p,q))continue;
  bool contains=false;for(std::size_t j=0;j<n;++j){if(j==p||j==i||j==q)continue;const auto&v=poly[j].point;if(SamePoint(v,a)||SamePoint(v,b)||SamePoint(v,c))continue;if(StrictTrianglePoint(v,a,b,c)){contains=true;break;}}if(contains)continue;
  out.insert(out.end(),{poly[p].index,poly[i].index,poly[q].index});poly.erase(poly.begin()+static_cast<std::ptrdiff_t>(i));--n;ear=true;stalled=0;break;}
  if(!ear){bool removed=false;for(std::size_t i=0;i<n;++i){const auto p=(i+n-1)%n,q=(i+1)%n;if(std::abs(ChunkCross(poly[p].point,poly[i].point,poly[q].point))<=kChunkEpsilon){poly.erase(poly.begin()+static_cast<std::ptrdiff_t>(i));--n;removed=true;break;}}if(!removed||++stalled>2)return false;}
 }
 if(n!=3||ChunkCross(poly[0].point,poly[1].point,poly[2].point)<=kChunkEpsilon)return false;out.insert(out.end(),{poly[0].index,poly[1].index,poly[2].index});return true;
}

[[nodiscard]] bool BuildStgMap02ChunkMesh(const strategos::map::StgMap02ChunkData&chunk,
 const strategos::map::StgMap02Manifest&manifest,strategos::map::MapRenderMesh&destination) {
 struct RingMesh{std::vector<IndexedMapPoint> points;bool hole=false;};
 strategos::map::MapRenderMesh mesh;constexpr float scale=1.0F/255.0F;
 std::size_t accepted_fragments=0;
 for(const auto&fragment:chunk.fragments){
  // Build each province transactionally: one bad fragment must not blank its chunk.
  const auto vertex_mark=mesh.fill_vertices.size(),fill_mark=mesh.fill_indices.size(),boundary_mark=mesh.boundary_indices.size();
  const auto rollback=[&](){mesh.fill_vertices.resize(vertex_mark);mesh.fill_indices.resize(fill_mark);mesh.boundary_indices.resize(boundary_mark);};
  const auto terrain=std::find_if(manifest.terrains.begin(),manifest.terrains.end(),[&](const auto&t){return t.id==fragment.terrain_id;});
  if(terrain==manifest.terrains.end()||fragment.ring_count==0||
     static_cast<std::uint64_t>(fragment.first_ring)+fragment.ring_count>chunk.rings.size())continue;
  std::vector<RingMesh> rings;rings.reserve(fragment.ring_count);bool valid=true;
  for(std::uint32_t ro=0;ro<fragment.ring_count&&valid;++ro){
   const auto&r=chunk.rings[fragment.first_ring+ro];
   if(r.vertex_count<3||r.flags>1||static_cast<std::uint64_t>(r.first_vertex)+r.vertex_count>chunk.vertices.size()||
      mesh.fill_vertices.size()>std::numeric_limits<std::uint32_t>::max()-r.vertex_count){valid=false;break;}
   RingMesh item;item.hole=r.flags==1;const auto base=static_cast<std::uint32_t>(mesh.fill_vertices.size());item.points.reserve(r.vertex_count);
   for(std::uint32_t vi=0;vi<r.vertex_count;++vi){
    const auto&p=chunk.vertices[r.first_vertex+vi];if(!std::isfinite(p.x)||!std::isfinite(p.y)){valid=false;break;}
    item.points.push_back({{p.x,p.y},base+vi});
    mesh.fill_vertices.push_back({p.x,p.y,static_cast<float>(terrain->elevation),
     static_cast<float>((terrain->rgba>>24U)&255U)*scale,static_cast<float>((terrain->rgba>>16U)&255U)*scale,
     static_cast<float>((terrain->rgba>>8U)&255U)*scale,static_cast<float>(terrain->rgba&255U)*scale});
   }
   if(!valid)break;
   for(std::uint32_t vi=0;vi<r.vertex_count;++vi){
    const auto&a=chunk.vertices[r.first_vertex+vi];const auto&b=chunk.vertices[r.first_vertex+(vi+1U)%r.vertex_count];
    if(IsChunkPartitionEdge(chunk,a,b))continue;
    mesh.boundary_indices.push_back(base+vi);mesh.boundary_indices.push_back(base+(vi+1U)%r.vertex_count);
   }
   rings.push_back(std::move(item));
  }
  if(!valid){rollback();continue;}
  std::vector<bool> assigned(rings.size(),false);
  for(std::size_t oi=0;oi<rings.size()&&valid;++oi){
   if(rings[oi].hole)continue;std::vector<std::vector<IndexedMapPoint>> holes;
   for(std::size_t hi=0;hi<rings.size();++hi)
    if(rings[hi].hole&&!assigned[hi]&&PointInRing(rings[hi].points.front().point,rings[oi].points)){
     holes.push_back(rings[hi].points);assigned[hi]=true;
    }
   if(!TriangulateStgMap02Polygon(rings[oi].points,std::move(holes),mesh.fill_indices))valid=false;
  }
  for(std::size_t i=0;i<rings.size();++i)if(rings[i].hole&&!assigned[i])valid=false;
  if(!valid){rollback();continue;}
  ++accepted_fragments;
 }
 if(accepted_fragments==0||mesh.fill_vertices.empty()||mesh.fill_indices.empty())return false;
 destination=std::move(mesh);return true;
}

}  // namespace

NativeMapRenderer::~NativeMapRenderer() = default;

bool NativeMapRenderer::CreateProgram() noexcept {
    const GLuint vertex_shader = CompileShader(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment_shader = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
    if (vertex_shader == 0 || fragment_shader == 0) {
        if (vertex_shader != 0) glDeleteShader(vertex_shader);
        if (fragment_shader != 0) glDeleteShader(fragment_shader);
        return false;
    }
    program_ = glCreateProgram();
    if (program_ == 0) {
        glDeleteShader(vertex_shader);
        glDeleteShader(fragment_shader);
        return false;
    }
    glAttachShader(program_, vertex_shader);
    glAttachShader(program_, fragment_shader);
    glLinkProgram(program_);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);
    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        DestroyProgram();
        return false;
    }
    map_min_location_ = glGetUniformLocation(program_, "uMapMin");
    map_size_location_ = glGetUniformLocation(program_, "uMapSize");
    map_correction_location_ = glGetUniformLocation(program_, "uMapCorrection");
    boundary_factor_location_ = glGetUniformLocation(program_, "uBoundaryFactor");
    camera_zoom_location_ = glGetUniformLocation(program_, "uCameraZoom");
    camera_pan_location_ = glGetUniformLocation(program_, "uCameraPan");
    return map_min_location_ >= 0 && map_size_location_ >= 0 &&
           map_correction_location_ >= 0 && boundary_factor_location_ >= 0 &&
           camera_zoom_location_ >= 0 && camera_pan_location_ >= 0;
}

void NativeMapRenderer::DestroyProgram() noexcept {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

bool NativeMapRenderer::Initialize(strategos::map::MapDataset dataset, const strategos::map::MapRenderMesh& mesh) {
    Shutdown();
    if (mesh.fill_vertices.empty() || mesh.fill_indices.empty() ||
        mesh.fill_vertices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.fill_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.boundary_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        return false;
    }
    float min_x = mesh.fill_vertices.front().x;
    float max_x = min_x;
    float min_y = mesh.fill_vertices.front().y;
    float max_y = min_y;
    for (const auto& vertex : mesh.fill_vertices) {
        min_x = std::min(min_x, vertex.x);
        max_x = std::max(max_x, vertex.x);
        min_y = std::min(min_y, vertex.y);
        max_y = std::max(max_y, vertex.y);
    }
    dataset_ = std::move(dataset);
    if (!hit_tester_.Build(dataset_)) return false;
    map_min_x_ = min_x;
    map_min_y_ = min_y;
    map_size_x_ = std::max(max_x - min_x, 1.0e-4F);
    map_size_y_ = std::max(max_y - min_y, 1.0e-4F);
    if (!CreateProgram()) {
        Shutdown();
        return false;
    }
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &fill_buffer_);
    glGenBuffers(1, &index_buffer_);
    glGenBuffers(1, &boundary_index_buffer_);
    glGenBuffers(1, &selected_boundary_buffer_);
    if (vertex_array_ == 0 || fill_buffer_ == 0 || index_buffer_ == 0 ||
        boundary_index_buffer_ == 0 || selected_boundary_buffer_ == 0) {
        Shutdown();
        return false;
    }
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.fill_vertices.size() * sizeof(strategos::map::MapRenderVertex)),
        mesh.fill_vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.fill_indices.size() * sizeof(std::uint32_t)),
        mesh.fill_indices.data(), GL_STATIC_DRAW);
    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, boundary_index_buffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.boundary_indices.size() * sizeof(std::uint32_t)),
        mesh.boundary_indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    index_count_ = static_cast<GLsizei>(mesh.fill_indices.size());
    boundary_index_count_ = static_cast<GLsizei>(mesh.boundary_indices.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    selected_boundary_vertex_count_ = 0;
    ready_ = glGetError() == GL_NO_ERROR;
    if (!ready_) Shutdown();
    return ready_;
}

bool NativeMapRenderer::InitializeStgMap02(const strategos::map::StgMap02Manifest& manifest) {
    Shutdown();
    const float min_x=static_cast<float>(manifest.world_min_x),min_y=static_cast<float>(manifest.world_min_y);
    const float max_x=static_cast<float>(manifest.world_max_x),max_y=static_cast<float>(manifest.world_max_y);
    if(!std::isfinite(min_x)||!std::isfinite(min_y)||!std::isfinite(max_x)||!std::isfinite(max_y)||!(max_x>min_x)||!(max_y>min_y)) return false;
    map_min_x_=min_x;map_min_y_=min_y;map_size_x_=max_x-min_x;map_size_y_=max_y-min_y;
    if(!CreateProgram()){Shutdown();return false;}
    glGenVertexArrays(1,&vertex_array_);glGenBuffers(1,&selected_boundary_buffer_);
    if(vertex_array_==0||selected_boundary_buffer_==0){Shutdown();return false;}
    glBindVertexArray(vertex_array_);
    // STGMAP02 uploads per-chunk VBOs and rebinds their pointers each draw.
    // Enable the attributes on this VAO once; otherwise ES 3.0 supplies the
    // generic default values and every province triangle collapses to a point.
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER,selected_boundary_buffer_);
    glBufferData(GL_ARRAY_BUFFER,0,nullptr,GL_DYNAMIC_DRAW);
    glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);
    index_count_=0;boundary_index_count_=0;selected_boundary_vertex_count_=0;
    ready_=glGetError()==GL_NO_ERROR;if(!ready_)Shutdown();return ready_;
}

void NativeMapRenderer::Resize(const std::int32_t width, const std::int32_t height) noexcept {
    if (width <= 0 || height <= 0) return;
    viewport_width_ = width;
    viewport_height_ = height;
    glViewport(0, 0, width, height);
    viewport_aspect_ = static_cast<float>(width) / static_cast<float>(height);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

void NativeMapRenderer::SetCamera(const float zoom, const float pan_x, const float pan_y) noexcept {
    camera_zoom_ = std::clamp(zoom, 1.0F, strategos::map::kMaximumCameraZoom);
    camera_pan_x_ = std::clamp(pan_x, -1.0F, 1.0F);
    camera_pan_y_ = std::clamp(pan_y, -1.0F, 1.0F);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

strategos::map::CameraPanLimits NativeMapRenderer::GetCameraPanLimits(
    const float zoom) const noexcept {
    return strategos::map::ComputeCameraPanLimits(
        map_size_x_ / map_size_y_, viewport_aspect_, zoom);
}

void NativeMapRenderer::SetSelectedProvince(const std::int32_t province_id) noexcept {
    selected_province_id_.store(province_id, std::memory_order_release);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

void NativeMapRenderer::RebuildSelectedProvinceOutline(const std::int32_t province_id) noexcept {
    if (!ready_ || selected_boundary_buffer_ == 0) return;
    std::vector<strategos::map::MapRenderVertex> outline;
    if (province_id >= 0 && viewport_width_ > 0 && viewport_height_ > 0 &&
        static_cast<std::size_t>(province_id) < dataset_.province_map().province_count()) {
        const auto correction = strategos::map::ComputeMapAspectCorrection(
            map_size_x_ / map_size_y_, viewport_aspect_);
        const float scale_x = correction.x * camera_zoom_ * static_cast<float>(viewport_width_);
        const float scale_y = correction.y * camera_zoom_ * static_cast<float>(viewport_height_);
        if (scale_x > 0.0F && scale_y > 0.0F) {
            constexpr float half_width_pixels = 1.5F;
            const auto make_vertex = [](const float x, const float y) {
                strategos::map::MapRenderVertex vertex{};
                vertex.x = x;
                vertex.y = y;
                vertex.red = 1.0F;
                vertex.green = 0.88F;
                vertex.blue = 0.12F;
                vertex.alpha = 1.0F;
                return vertex;
            };
            for (const auto& ring : dataset_.Rings(
                     static_cast<strategos::map::ProvinceId>(province_id))) {
                const auto vertices = dataset_.Vertices(ring);
                if (vertices.size() < 2) continue;
                for (std::size_t i = 0; i < vertices.size(); ++i) {
                    const auto& a = vertices[i];
                    const auto& b = vertices[(i + 1) % vertices.size()];
                    const float dx = (b.x - a.x) / map_size_x_ * scale_x;
                    const float dy = (b.y - a.y) / map_size_y_ * scale_y;
                    const float length = std::hypot(dx, dy);
                    if (!(length > 1.0e-5F)) continue;
                    const float nx = -dy / length * half_width_pixels;
                    const float ny =  dx / length * half_width_pixels;
                    const float ox = nx * map_size_x_ / scale_x;
                    const float oy = ny * map_size_y_ / scale_y;
                    const auto ap = make_vertex(a.x + ox, a.y + oy);
                    const auto am = make_vertex(a.x - ox, a.y - oy);
                    const auto bp = make_vertex(b.x + ox, b.y + oy);
                    const auto bm = make_vertex(b.x - ox, b.y - oy);
                    outline.insert(outline.end(), {ap, am, bp, bp, am, bm});
                }
            }
        }
    }
    if (outline.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        selected_boundary_vertex_count_ = 0;
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(outline.size() * sizeof(strategos::map::MapRenderVertex)),
        outline.empty() ? nullptr : outline.data(), GL_DYNAMIC_DRAW);
    selected_boundary_vertex_count_ = static_cast<GLsizei>(outline.size());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void NativeMapRenderer::Draw() noexcept {
    if (!ready_) return;
    if (selected_outline_dirty_.exchange(false, std::memory_order_acq_rel)) {
        RebuildSelectedProvinceOutline(selected_province_id_.load(std::memory_order_acquire));
    }
    glClearColor(0.035F, 0.075F, 0.105F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program_);
    glUniform2f(map_min_location_, map_min_x_, map_min_y_);
    glUniform2f(map_size_location_, map_size_x_, map_size_y_);
    const auto aspect_correction = strategos::map::ComputeMapAspectCorrection(
        map_size_x_ / map_size_y_, viewport_aspect_);
    glUniform2f(map_correction_location_, aspect_correction.x, aspect_correction.y);
    glUniform1f(camera_zoom_location_, camera_zoom_);
    const auto pan_limits = GetCameraPanLimits(camera_zoom_);
    glUniform2f(camera_pan_location_,
        strategos::map::CameraPanFractionToClip(camera_pan_x_, pan_limits.x),
        strategos::map::CameraPanFractionToClip(camera_pan_y_, pan_limits.y));
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vertex_array_);
    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glUniform1f(boundary_factor_location_, 1.0F);
    glDrawElements(GL_TRIANGLES, index_count_, GL_UNSIGNED_INT, nullptr);
    if (boundary_index_count_ > 0) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, boundary_index_buffer_);
        glUniform1f(boundary_factor_location_, 0.38F);
        glDrawElements(GL_LINES, boundary_index_count_, GL_UNSIGNED_INT, nullptr);
    }
    if (selected_boundary_vertex_count_ > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
        glUniform1f(boundary_factor_location_, 1.0F);
        glDrawArrays(GL_TRIANGLES, 0, selected_boundary_vertex_count_);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
}



void NativeMapRenderer::DeleteStgMap02GpuChunk(StgMap02GpuChunk& chunk) noexcept {
    if (chunk.vertex_buffer != 0) glDeleteBuffers(1, &chunk.vertex_buffer);
    if (chunk.index_buffer != 0) glDeleteBuffers(1, &chunk.index_buffer);
    if (chunk.boundary_buffer != 0) glDeleteBuffers(1, &chunk.boundary_buffer);
    chunk = {};
}

bool NativeMapRenderer::UploadStgMap02Chunk(
    const std::uint32_t chunk_index,
    const strategos::map::MapRenderMesh& mesh,
    const std::span<const std::uint32_t> visible_chunks) {
    if (stgmap02_gpu_chunks_.find(chunk_index) != stgmap02_gpu_chunks_.end()) return true;
    if (mesh.fill_vertices.empty() || mesh.fill_indices.empty() ||
        mesh.fill_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.boundary_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        return false;
    }
    const std::size_t vertex_bytes = mesh.fill_vertices.size() * sizeof(strategos::map::MapRenderVertex);
    const std::size_t index_bytes = mesh.fill_indices.size() * sizeof(std::uint32_t);
    const std::size_t boundary_bytes = mesh.boundary_indices.size() * sizeof(std::uint32_t);
    if (vertex_bytes > kStgMap02GpuBudgetBytes ||
        index_bytes > kStgMap02GpuBudgetBytes - vertex_bytes ||
        boundary_bytes > kStgMap02GpuBudgetBytes - vertex_bytes - index_bytes) {
        return false;
    }
    const std::size_t required_bytes = vertex_bytes + index_bytes + boundary_bytes;
    if (required_bytes == 0U || required_bytes > kStgMap02GpuBudgetBytes ||
        vertex_bytes > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) ||
        index_bytes > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) ||
        boundary_bytes > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max())) {
        return false;
    }

    while (stgmap02_gpu_resident_bytes_ > kStgMap02GpuBudgetBytes - required_bytes) {
        auto victim = stgmap02_gpu_chunks_.end();
        for (auto candidate = stgmap02_gpu_chunks_.begin();
             candidate != stgmap02_gpu_chunks_.end(); ++candidate) {
            if (std::find(visible_chunks.begin(), visible_chunks.end(), candidate->first) !=
                visible_chunks.end()) {
                continue;
            }
            if (victim == stgmap02_gpu_chunks_.end() ||
                candidate->second.last_use < victim->second.last_use) {
                victim = candidate;
            }
        }
        // Do not evict geometry selected for the current frame. Keep the
        // STGMAP01 fallback visible if the working set exceeds the GPU budget.
        if (victim == stgmap02_gpu_chunks_.end()) return false;
        stgmap02_gpu_resident_bytes_ -= victim->second.bytes;
        DeleteStgMap02GpuChunk(victim->second);
        stgmap02_gpu_chunks_.erase(victim);
    }

    StgMap02GpuChunk uploaded;
    while (glGetError() != GL_NO_ERROR) {}
    glGenBuffers(1, &uploaded.vertex_buffer);
    glGenBuffers(1, &uploaded.index_buffer);
    glGenBuffers(1, &uploaded.boundary_buffer);
    if (uploaded.vertex_buffer == 0 || uploaded.index_buffer == 0 ||
        uploaded.boundary_buffer == 0) {
        DeleteStgMap02GpuChunk(uploaded);
        return false;
    }
    glBindBuffer(GL_ARRAY_BUFFER, uploaded.vertex_buffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertex_bytes),
                 mesh.fill_vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, uploaded.index_buffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(index_bytes),
                 mesh.fill_indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, uploaded.boundary_buffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(boundary_bytes),
                 mesh.boundary_indices.empty() ? nullptr : mesh.boundary_indices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    if (glGetError() != GL_NO_ERROR) {
        DeleteStgMap02GpuChunk(uploaded);
        return false;
    }
    uploaded.index_count = static_cast<GLsizei>(mesh.fill_indices.size());
    uploaded.boundary_index_count = static_cast<GLsizei>(mesh.boundary_indices.size());
    uploaded.bytes = required_bytes;
    uploaded.last_use = ++stgmap02_gpu_clock_;
    stgmap02_gpu_chunks_.emplace(chunk_index, uploaded);
    stgmap02_gpu_resident_bytes_ += required_bytes;
    return true;
}

bool NativeMapRenderer::DrawStgMap02(
    const strategos::map::StgMap02Manifest& manifest,
    strategos::map::StgMap02ChunkCache& cpu_cache,
    const std::span<const std::uint32_t> visible_chunks) noexcept {
    if (!ready_ || viewport_aspect_ <= 0.0F) return false;
    try {
        const float world_min_x = static_cast<float>(manifest.world_min_x);
        const float world_min_y = static_cast<float>(manifest.world_min_y);
        const float world_size_x = static_cast<float>(manifest.world_max_x - manifest.world_min_x);
        const float world_size_y = static_cast<float>(manifest.world_max_y - manifest.world_min_y);
        if (!std::isfinite(world_min_x) || !std::isfinite(world_min_y) ||
            !std::isfinite(world_size_x) || !std::isfinite(world_size_y) ||
            world_size_x <= 0.0F || world_size_y <= 0.0F) {
            return false;
        }

        // The selection stroke is built from the same visible STGMAP02 rings as the fill geometry.
        std::vector<strategos::map::MapRenderVertex> selected_outline;
        const auto selected_id=selected_province_id_.load(std::memory_order_acquire);
        if(selected_id>=0 && viewport_width_>0 && viewport_height_>0) {
            const auto corr=strategos::map::ComputeMapAspectCorrection(world_size_x/world_size_y,viewport_aspect_);
            const float sx=corr.x*camera_zoom_*static_cast<float>(viewport_width_);
            const float sy=corr.y*camera_zoom_*static_cast<float>(viewport_height_);
            if(sx>0.0F && sy>0.0F) {
                constexpr float half=1.5F;
                const auto make=[](float x,float y){ strategos::map::MapRenderVertex v{}; v.x=x; v.y=y; v.red=1.0F; v.green=0.88F; v.blue=0.12F; v.alpha=1.0F; return v; };
                for(const auto ci:visible_chunks) {
                    const auto lease=cpu_cache.Get(ci); if(!lease) continue;
                    for(const auto& fragment:lease->fragments) {
                        if(fragment.province_id!=static_cast<std::uint32_t>(selected_id) ||
                           static_cast<std::uint64_t>(fragment.first_ring)+fragment.ring_count>lease->rings.size()) continue;
                        for(std::uint32_t r=0;r<fragment.ring_count;++r) {
                            const auto& ring=lease->rings[fragment.first_ring+r];
                            if(ring.vertex_count<2U || static_cast<std::uint64_t>(ring.first_vertex)+ring.vertex_count>lease->vertices.size()) continue;
                            for(std::uint32_t i=0;i<ring.vertex_count;++i) {
                                const auto& a=lease->vertices[ring.first_vertex+i];
                                const auto& b=lease->vertices[ring.first_vertex+(i+1U)%ring.vertex_count];
                                if(IsChunkPartitionEdge(*lease,a,b)) continue;
                                const float dx=(b.x-a.x)/world_size_x*sx, dy=(b.y-a.y)/world_size_y*sy, len=std::hypot(dx,dy);
                                if(!(len>1.0e-5F)) continue;
                                const float nx=-dy/len*half, ny=dx/len*half, ox=nx*world_size_x/sx, oy=ny*world_size_y/sy;
                                const auto ap=make(a.x+ox,a.y+oy), am=make(a.x-ox,a.y-oy);
                                const auto bp=make(b.x+ox,b.y+oy), bm=make(b.x-ox,b.y-oy);
                                selected_outline.insert(selected_outline.end(),{ap,am,bp,bp,am,bm});
                            }
                        }
                    }
                }
            }
        }
        if(selected_outline.size()<=static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
            glBindBuffer(GL_ARRAY_BUFFER,selected_boundary_buffer_);
            glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(selected_outline.size()*sizeof(strategos::map::MapRenderVertex)),selected_outline.empty()?nullptr:selected_outline.data(),GL_DYNAMIC_DRAW);
            selected_boundary_vertex_count_=static_cast<GLsizei>(selected_outline.size());
            glBindBuffer(GL_ARRAY_BUFFER,0);
        }

        bool uploaded_this_frame = false;
        for (const auto chunk_index : visible_chunks) {
            if (chunk_index >= manifest.chunks.size() ||
                stgmap02_gpu_chunks_.find(chunk_index) != stgmap02_gpu_chunks_.end()) {
                continue;
            }
            const auto lease = cpu_cache.Get(chunk_index);
            if (!lease) continue;
            strategos::map::MapRenderMesh mesh;
            if (!BuildStgMap02ChunkMesh(*lease, manifest, mesh)) continue;
            if (UploadStgMap02Chunk(chunk_index, mesh, visible_chunks)) {
                uploaded_this_frame = true;
                break;  // Spread GPU uploads across frames on low-memory devices.
            }
        }

        glClearColor(0.035F,0.075F,0.105F,1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
        if(visible_chunks.empty()) return false;
        glUseProgram(program_);
        glUniform2f(map_min_location_, world_min_x, world_min_y);
        glUniform2f(map_size_location_, world_size_x, world_size_y);
        const auto correction = strategos::map::ComputeMapAspectCorrection(
            world_size_x / world_size_y, viewport_aspect_);
        glUniform2f(map_correction_location_, correction.x, correction.y);
        glUniform1f(camera_zoom_location_, camera_zoom_);
        const auto stg_pan_limits = strategos::map::ComputeCameraPanLimits(
            world_size_x / world_size_y, viewport_aspect_, camera_zoom_);
        glUniform2f(camera_pan_location_,
            strategos::map::CameraPanFractionToClip(camera_pan_x_, stg_pan_limits.x),
            strategos::map::CameraPanFractionToClip(camera_pan_y_, stg_pan_limits.y));

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindVertexArray(vertex_array_);
        constexpr GLsizei stride =
            static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
        for (const auto chunk_index : visible_chunks) {
            auto found = stgmap02_gpu_chunks_.find(chunk_index);
            if (found == stgmap02_gpu_chunks_.end()) continue;
            auto& gpu = found->second;
            gpu.last_use = ++stgmap02_gpu_clock_;
            glBindBuffer(GL_ARRAY_BUFFER, gpu.vertex_buffer);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
            glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.index_buffer);
            glUniform1f(boundary_factor_location_, 1.0F);
            glDrawElements(GL_TRIANGLES, gpu.index_count, GL_UNSIGNED_INT, nullptr);
            if (gpu.boundary_index_count > 0) {
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.boundary_buffer);
                glUniform1f(boundary_factor_location_, 0.38F);
                glDrawElements(GL_LINES, gpu.boundary_index_count, GL_UNSIGNED_INT, nullptr);
            }
        }

        // Draw STGMAP02-derived selection vertices under the active STGMAP02 transform.
        if (selected_boundary_vertex_count_ > 0) {
            glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
            glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
            glUniform1f(boundary_factor_location_, 1.0F);
            glDrawArrays(GL_TRIANGLES, 0, selected_boundary_vertex_count_);
        }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_BLEND);

        if (uploaded_this_frame) {
            for (const auto chunk_index : visible_chunks) {
                if (chunk_index >= manifest.chunks.size() ||
                    stgmap02_gpu_chunks_.find(chunk_index) != stgmap02_gpu_chunks_.end()) continue;
                if (cpu_cache.Get(chunk_index)) return true;
            }
        }
        return false;
    } catch (...) {
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_BLEND);
        return false;
    }
}

std::int32_t NativeMapRenderer::HitTestStgMap02Screen(
    const float px,const float py,const strategos::map::StgMap02Manifest& manifest,
    strategos::map::StgMap02ChunkCache& cache,const std::span<const std::uint32_t> visible) const noexcept {
    if(!ready_ || viewport_width_<=0 || viewport_height_<=0 || !std::isfinite(px) || !std::isfinite(py) ||
       px<0 || py<0 || px>=static_cast<float>(viewport_width_) || py>=static_cast<float>(viewport_height_)) return -1;
    // -2 means visible geometry is still decoding; it is not an ocean miss.
    for(const auto ci:visible) if(!cache.Get(ci)) return -2;
    const float minx=static_cast<float>(manifest.world_min_x), miny=static_cast<float>(manifest.world_min_y);
    const float wx=static_cast<float>(manifest.world_max_x-manifest.world_min_x), wy=static_cast<float>(manifest.world_max_y-manifest.world_min_y);
    if(!(wx>0.0F) || !(wy>0.0F)) return -1;
    const float cx=2.0F*px/static_cast<float>(viewport_width_)-1.0F, cy=1.0F-2.0F*py/static_cast<float>(viewport_height_);
    const auto correction=strategos::map::ComputeMapAspectCorrection(wx/wy,viewport_aspect_);
    const auto limits=strategos::map::ComputeCameraPanLimits(wx/wy,viewport_aspect_,camera_zoom_);
    const float panx=strategos::map::CameraPanFractionToClip(camera_pan_x_,limits.x), pany=strategos::map::CameraPanFractionToClip(camera_pan_y_,limits.y);
    const float x=minx+((((cx-panx)/camera_zoom_)/correction.x+1.0F)*0.5F)*wx;
    const float y=miny+((((cy-pany)/camera_zoom_)/correction.y+1.0F)*0.5F)*wy;
    for(const auto ci:visible) {
        const auto chunk=cache.Get(ci); if(!chunk) continue;
        for(const auto& fragment:chunk->fragments) {
            if(fragment.province_id>=manifest.province_count || static_cast<std::uint64_t>(fragment.first_ring)+fragment.ring_count>chunk->rings.size()) continue;
            bool inside=false;
            for(std::uint32_t r=0;r<fragment.ring_count;++r)
                if(PointInStgMap02Ring(*chunk,chunk->rings[fragment.first_ring+r],x,y)) inside=!inside;
            if(inside) return static_cast<std::int32_t>(fragment.province_id);
        }
    }
    return -1;
}


std::vector<std::int32_t> NativeMapRenderer::VisibleProvinceScreenBounds(
    const strategos::map::StgMap02Manifest& manifest,
    strategos::map::StgMap02ChunkCache& cache,
    const std::span<const std::uint32_t> visible) const {
    struct Bounds final {
        float min_x = std::numeric_limits<float>::max();
        float min_y = std::numeric_limits<float>::max();
        float max_x = std::numeric_limits<float>::lowest();
        float max_y = std::numeric_limits<float>::lowest();
    };
    std::vector<Bounds> bounds(manifest.province_count);
    if (!ready_ || viewport_width_ <= 0 || viewport_height_ <= 0 ||
        manifest.province_count == 0U) return {};
    for (const auto chunk_index : visible) {
        const auto chunk = cache.Get(chunk_index);
        if (!chunk) continue;
        for (const auto& fragment : chunk->fragments) {
            if (fragment.province_id >= bounds.size() || fragment.ring_count == 0U ||
                static_cast<std::uint64_t>(fragment.first_ring) + fragment.ring_count >
                    chunk->rings.size()) continue;
            auto& box = bounds[fragment.province_id];
            for (std::uint32_t ring_offset = 0; ring_offset < fragment.ring_count; ++ring_offset) {
                const auto& ring = chunk->rings[fragment.first_ring + ring_offset];
                if (ring.vertex_count < 3U ||
                    static_cast<std::uint64_t>(ring.first_vertex) + ring.vertex_count >
                        chunk->vertices.size()) continue;
                for (std::uint32_t vertex_offset = 0; vertex_offset < ring.vertex_count; ++vertex_offset) {
                    const auto& point = chunk->vertices[ring.first_vertex + vertex_offset];
                    if (!std::isfinite(point.x) || !std::isfinite(point.y)) continue;
                    box.min_x = std::min(box.min_x, point.x);
                    box.min_y = std::min(box.min_y, point.y);
                    box.max_x = std::max(box.max_x, point.x);
                    box.max_y = std::max(box.max_y, point.y);
                }
            }
        }
    }
    const float world_min_x = static_cast<float>(manifest.world_min_x);
    const float world_min_y = static_cast<float>(manifest.world_min_y);
    const float world_size_x = static_cast<float>(manifest.world_max_x - manifest.world_min_x);
    const float world_size_y = static_cast<float>(manifest.world_max_y - manifest.world_min_y);
    if (!(world_size_x > 0.0F) || !(world_size_y > 0.0F)) return {};
    const auto correction = strategos::map::ComputeMapAspectCorrection(
        world_size_x / world_size_y, viewport_aspect_);
    const auto limits = strategos::map::ComputeCameraPanLimits(
        world_size_x / world_size_y, viewport_aspect_, camera_zoom_);
    const float pan_x = strategos::map::CameraPanFractionToClip(camera_pan_x_, limits.x);
    const float pan_y = strategos::map::CameraPanFractionToClip(camera_pan_y_, limits.y);
    const auto screen_x = [&](float x) {
        const float normalized = ((x - world_min_x) / world_size_x) * 2.0F - 1.0F;
        const float clip = normalized * correction.x * camera_zoom_ + pan_x;
        return (clip + 1.0F) * 0.5F * static_cast<float>(viewport_width_);
    };
    const auto screen_y = [&](float y) {
        const float normalized = ((y - world_min_y) / world_size_y) * 2.0F - 1.0F;
        const float clip = normalized * correction.y * camera_zoom_ + pan_y;
        return (1.0F - clip) * 0.5F * static_cast<float>(viewport_height_);
    };
    std::vector<std::int32_t> result;
    result.reserve(bounds.size() * 5U);
    for (std::size_t id = 0; id < bounds.size(); ++id) {
        const auto& box = bounds[id];
        if (!(box.min_x <= box.max_x) || !(box.min_y <= box.max_y)) continue;
        const float left = std::min(screen_x(box.min_x), screen_x(box.max_x));
        const float right = std::max(screen_x(box.min_x), screen_x(box.max_x));
        const float top = std::min(screen_y(box.min_y), screen_y(box.max_y));
        const float bottom = std::max(screen_y(box.min_y), screen_y(box.max_y));
        if (right < 0.0F || bottom < 0.0F ||
            left >= static_cast<float>(viewport_width_) ||
            top >= static_cast<float>(viewport_height_)) continue;
        result.push_back(static_cast<std::int32_t>(id));
        result.push_back(static_cast<std::int32_t>(std::clamp(left, 0.0F, static_cast<float>(viewport_width_))));
        result.push_back(static_cast<std::int32_t>(std::clamp(top, 0.0F, static_cast<float>(viewport_height_))));
        result.push_back(static_cast<std::int32_t>(std::clamp(right, 0.0F, static_cast<float>(viewport_width_))));
        result.push_back(static_cast<std::int32_t>(std::clamp(bottom, 0.0F, static_cast<float>(viewport_height_))));
    }
    return result;
}

std::int32_t NativeMapRenderer::HitTestScreen(
    const float pixel_x, const float pixel_y) const noexcept {
    if (!ready_ || viewport_width_ <= 0 || viewport_height_ <= 0 ||
        !std::isfinite(pixel_x) || !std::isfinite(pixel_y) ||
        pixel_x < 0.0F || pixel_y < 0.0F ||
        pixel_x >= static_cast<float>(viewport_width_) ||
        pixel_y >= static_cast<float>(viewport_height_)) return -1;
    const float clip_x = 2.0F * pixel_x / static_cast<float>(viewport_width_) - 1.0F;
    const float clip_y = 1.0F - 2.0F * pixel_y / static_cast<float>(viewport_height_);
    const auto correction = strategos::map::ComputeMapAspectCorrection(
        map_size_x_ / map_size_y_, viewport_aspect_);
    const auto limits = GetCameraPanLimits(camera_zoom_);
    const float pan_x = strategos::map::CameraPanFractionToClip(camera_pan_x_, limits.x);
    const float pan_y = strategos::map::CameraPanFractionToClip(camera_pan_y_, limits.y);
    const float normalized_x = (((clip_x - pan_x) / camera_zoom_) / correction.x + 1.0F) * 0.5F;
    const float normalized_y = (((clip_y - pan_y) / camera_zoom_) / correction.y + 1.0F) * 0.5F;
    const strategos::map::MapPoint point{
        map_min_x_ + normalized_x * map_size_x_,
        map_min_y_ + normalized_y * map_size_y_
    };
    strategos::map::ProvinceId id = 0;
    return hit_tester_.HitTest(dataset_, point.x, point.y, id)
        ? static_cast<std::int32_t>(id) : -1;
}

void NativeMapRenderer::AbandonContext() noexcept {
    ready_ = false;
    program_ = 0;
    vertex_array_ = 0;
    fill_buffer_ = 0;
    index_buffer_ = 0;
    boundary_index_buffer_ = 0;
    selected_boundary_buffer_ = 0;
    selected_boundary_vertex_count_ = 0;
    index_count_ = 0;
    boundary_index_count_ = 0;
    stgmap02_gpu_chunks_.clear();
    stgmap02_gpu_resident_bytes_ = 0;
}

void NativeMapRenderer::Shutdown() noexcept {
    ready_ = false;
    const bool context_available = glGetString(GL_VERSION) != nullptr;
    if (!context_available) {
        stgmap02_gpu_chunks_.clear();
        stgmap02_gpu_resident_bytes_ = 0;
        boundary_index_buffer_ = 0;
        selected_boundary_buffer_ = 0;
        selected_boundary_vertex_count_ = 0;
        index_buffer_ = 0;
        fill_buffer_ = 0;
        vertex_array_ = 0;
        program_ = 0;
        index_count_ = 0;
        boundary_index_count_ = 0;
        return;
    }
    for (auto& entry : stgmap02_gpu_chunks_) {
        DeleteStgMap02GpuChunk(entry.second);
    }
    stgmap02_gpu_chunks_.clear();
    stgmap02_gpu_resident_bytes_ = 0;
    if (boundary_index_buffer_ != 0) {
        glDeleteBuffers(1, &boundary_index_buffer_);
        boundary_index_buffer_ = 0;
    }
    if (selected_boundary_buffer_ != 0) {
        glDeleteBuffers(1, &selected_boundary_buffer_);
        selected_boundary_buffer_ = 0;
    }
    selected_boundary_vertex_count_ = 0;
    if (index_buffer_ != 0) {
        glDeleteBuffers(1, &index_buffer_);
        index_buffer_ = 0;
    }
    if (fill_buffer_ != 0) {
        glDeleteBuffers(1, &fill_buffer_);
        fill_buffer_ = 0;
    }
    if (vertex_array_ != 0) {
        glDeleteVertexArrays(1, &vertex_array_);
        vertex_array_ = 0;
    }
    DestroyProgram();
    index_count_ = 0;
    boundary_index_count_ = 0;
}

}  // namespace strategos::android
