#include "strategos/map/map_layer_runtime_contract.hpp"
#include <array>
#include <limits>
namespace strategos::map {
namespace {
bool Known(MapLayerKind k) noexcept {switch(k){case MapLayerKind::Province:case MapLayerKind::Elevation:case MapLayerKind::Terrain:case MapLayerKind::Topology:case MapLayerKind::Political:return true;}return false;}
std::size_t Index(MapLayerKind k) noexcept{return static_cast<std::size_t>(k)-1U;}
bool Add(std::size_t v,std::size_t& t) noexcept{if(v>std::numeric_limits<std::size_t>::max()-t)return false;t+=v;return true;}
}
MapRuntimeContractResult ValidateMapMemoryBudgetPlan(const MapMemoryBudgetPlan& p) noexcept {
 std::array<bool,kMapLayerCount> seen{};std::size_t c=0,g=0,s=0;
 for(const auto& l:p.layers){if(!Known(l.kind))return {MapRuntimeContractError::UnknownLayerKind};auto i=Index(l.kind);if(seen[i])return {MapRuntimeContractError::DuplicateLayerBudget};seen[i]=true;
  if(!Add(l.cpu_cache_bytes,c)||!Add(l.gpu_cache_bytes,g)||!Add(l.staging_bytes,s))return {MapRuntimeContractError::BudgetArithmeticOverflow};
  if(c>p.total_cpu_cache_bytes||g>p.total_gpu_cache_bytes||s>p.total_staging_bytes)return {MapRuntimeContractError::LayerBudgetsExceedGlobalCap};}
 for(bool v:seen) {
  if(!v) return {MapRuntimeContractError::MissingLayerBudget};
 }
 return {};
}
bool CanTransitionMapLayer(MapLayerRuntimeState a,MapLayerRuntimeState b) noexcept {
 switch(a){case MapLayerRuntimeState::Unloaded:return b==MapLayerRuntimeState::Loading;
 case MapLayerRuntimeState::Loading:return b==MapLayerRuntimeState::Ready||b==MapLayerRuntimeState::Failed||b==MapLayerRuntimeState::Unloaded;
 case MapLayerRuntimeState::Ready:return b==MapLayerRuntimeState::Evicted||b==MapLayerRuntimeState::Failed;
 case MapLayerRuntimeState::Failed:return b==MapLayerRuntimeState::Unloaded||b==MapLayerRuntimeState::Loading;
 case MapLayerRuntimeState::Evicted:return b==MapLayerRuntimeState::Loading||b==MapLayerRuntimeState::Unloaded;}return false;
}
MapLayerVisibility::MapLayerVisibility() noexcept{visible_.fill(true);}
bool MapLayerVisibility::SetVisible(MapLayerKind k,bool v) noexcept{if(!Known(k))return false;visible_[Index(k)]=v;return true;}
bool MapLayerVisibility::IsVisible(MapLayerKind k) const noexcept{return Known(k)&&visible_[Index(k)];}
std::array<MapRenderPass,kMapRenderPassCount> MapRenderPassOrder() noexcept{return {MapRenderPass::ProvinceBase,MapRenderPass::ElevationRelief,MapRenderPass::TerrainSurface,MapRenderPass::TopologyOverlay,MapRenderPass::ProvinceBorders,MapRenderPass::PoliticalOverlay};}
std::size_t BuildMapLayerRenderSchedule(const MapLayerVisibility& v,std::array<MapRenderPass,kMapRenderPassCount>& out) noexcept{const auto order=MapRenderPassOrder();std::size_t n=0;for(auto pass:order){bool visible=false;switch(pass){case MapRenderPass::ProvinceBase:case MapRenderPass::ProvinceBorders:visible=v.IsVisible(MapLayerKind::Province);break;case MapRenderPass::ElevationRelief:visible=v.IsVisible(MapLayerKind::Elevation);break;case MapRenderPass::TerrainSurface:visible=v.IsVisible(MapLayerKind::Terrain);break;case MapRenderPass::TopologyOverlay:visible=v.IsVisible(MapLayerKind::Topology);break;case MapRenderPass::PoliticalOverlay:visible=v.IsVisible(MapLayerKind::Political);break;}if(visible)out[n++]=pass;}return n;}
}
