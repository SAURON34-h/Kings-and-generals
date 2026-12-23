#include "strategos/map/map_layer_descriptor.hpp"
#include "strategos/map/map_layer_runtime_contract.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>
#include <vector>
namespace { using namespace strategos::map;
bool Check(bool x,std::string_view m){if(!x)std::cerr<<"FAILED: "<<m<<'\n';return x;}
MapLayerDescriptor D(MapLayerKind k){MapLayerDescriptor d;d.kind=k;d.map_set_id="world";d.era_map_id="medieval-1200";d.era_map_revision=3;d.coordinate_reference_id="equirectangular-v1";d.data_format_major=k==MapLayerKind::Province?2:1;d.province_count=200;return d;}
bool Descriptors(){
 std::vector<MapLayerDescriptor> v{D(MapLayerKind::Province),D(MapLayerKind::Elevation),D(MapLayerKind::Terrain),D(MapLayerKind::Hydrography),D(MapLayerKind::Political)};
 std::array<MapLayerDataFormatSupport,kMapLayerCount> supported{{{MapLayerKind::Province,2,0},{MapLayerKind::Elevation,1,0},{MapLayerKind::Terrain,1,0},{MapLayerKind::Hydrography,1,0},{MapLayerKind::Political,1,0}}};
 if(!Check(ValidateMapLayerSet(v,supported).ok(),"supported layer formats accepted"))return false;
 auto bad_major=v;bad_major[1].data_format_major=2;
 if(!Check(ValidateMapLayerSet(bad_major,supported).error==MapLayerValidationError::UnsupportedDataFormatVersion,"unsupported Elevation major rejected"))return false;
 auto bad_minor=v;bad_minor[2].data_format_minor=1;
 if(!Check(ValidateMapLayerSet(bad_minor,supported).error==MapLayerValidationError::UnsupportedDataFormatVersion,"unsupported Terrain minor rejected"))return false;
 auto independent=v;auto independent_support=supported;
 for(std::size_t i=0;i<independent.size();++i){independent[i].data_format_major=static_cast<std::uint16_t>(i+2U);independent_support[i].major=static_cast<std::uint16_t>(i+2U);}
 if(!Check(ValidateMapLayerSet(independent,independent_support).ok(),"each layer has independent supported format version"))return false;
 std::vector<MapLayerDataFormatSupport> incomplete_support(supported.begin(),supported.end());incomplete_support.pop_back();
 if(!Check(ValidateMapLayerSet(v,incomplete_support).error==MapLayerValidationError::MissingDataFormatSupport,"missing layer format support rejected"))return false;
 auto duplicate_support=supported;duplicate_support[1].kind=MapLayerKind::Political;
 if(!Check(ValidateMapLayerSet(v,duplicate_support).error==MapLayerValidationError::DuplicateDataFormatSupport,"duplicate format support rejected"))return false;
 auto dup=ValidateMapLayerSet(std::vector<MapLayerDescriptor>{D(MapLayerKind::Province),D(MapLayerKind::Terrain),D(MapLayerKind::Terrain)},supported);
 if(!Check(dup.error==MapLayerValidationError::DuplicateLayerKind,"duplicate layer rejected"))return false;
 auto miss=ValidateMapLayerSet(std::vector<MapLayerDescriptor>{D(MapLayerKind::Terrain)},supported);
 if(!Check(miss.error==MapLayerValidationError::MissingProvinceLayer,"province required"))return false;
 auto e=D(MapLayerKind::Elevation);e.era_map_revision++;
 auto mismatch=ValidateMapLayerSet(std::vector<MapLayerDescriptor>{D(MapLayerKind::Province),e},supported);
 if(!Check(mismatch.error==MapLayerValidationError::InconsistentMapIdentity,"era revision mismatch rejected"))return false;
 e=D(MapLayerKind::Elevation);e.descriptor_schema_major=2;
 auto schema=ValidateMapLayerSet(std::vector<MapLayerDescriptor>{D(MapLayerKind::Province),e},supported);
 return Check(schema.error==MapLayerValidationError::UnsupportedDescriptorSchema,"unknown descriptor schema rejected");
}
bool References(){auto p=D(MapLayerKind::Province);std::vector<std::uint32_t> ids{0,7,199};if(!Check(ValidateProvinceReferences(p,"medieval-1200",ids).ok(),"valid map-local refs accepted"))return false;auto cross=ValidateProvinceReferences(p,"modern-2020",ids);if(!Check(cross.error==MapLayerValidationError::CrossEraReference,"cross-era ref rejected"))return false;std::vector<std::uint32_t> bad{200};auto range=ValidateProvinceReferences(p,"medieval-1200",bad);return Check(range.error==MapLayerValidationError::ProvinceIdOutOfRange,"out-of-range ID rejected");}
MapMemoryBudgetPlan Budget(){MapMemoryBudgetPlan p;p.total_cpu_cache_bytes=32U<<20U;p.total_gpu_cache_bytes=24U<<20U;p.total_staging_bytes=8U<<20U;p.layers={{{MapLayerKind::Province,24U<<20U,16U<<20U,4U<<20U},{MapLayerKind::Elevation,4U<<20U,4U<<20U,2U<<20U},{MapLayerKind::Terrain,2U<<20U,2U<<20U,1U<<20U},{MapLayerKind::Hydrography,1U<<20U,1U<<20U,1U<<20U},{MapLayerKind::Political,1U<<20U,1U<<20U,0}}};return p;}
bool Budgets(){auto p=Budget();if(!Check(ValidateMapMemoryBudgetPlan(p).ok(),"per-layer budgets fit aggregate caps"))return false;p.layers[1].cpu_cache_bytes=16U<<20U;if(!Check(ValidateMapMemoryBudgetPlan(p).error==MapRuntimeContractError::LayerBudgetsExceedGlobalCap,"CPU overcommit rejected"))return false;p=Budget();p.layers[4].kind=MapLayerKind::Province;if(!Check(ValidateMapMemoryBudgetPlan(p).error==MapRuntimeContractError::DuplicateLayerBudget,"duplicate budget rejected"))return false;p=Budget();p.total_staging_bytes=0;if(!Check(ValidateMapMemoryBudgetPlan(p).error==MapRuntimeContractError::LayerBudgetsExceedGlobalCap,"staging overcommit rejected"))return false;p=Budget();p.total_cpu_cache_bytes=std::numeric_limits<std::size_t>::max();p.layers[0].cpu_cache_bytes=std::numeric_limits<std::size_t>::max();p.layers[1].cpu_cache_bytes=1;return Check(ValidateMapMemoryBudgetPlan(p).error==MapRuntimeContractError::BudgetArithmeticOverflow,"budget overflow rejected");}
bool LifecycleAndRender(){if(!Check(CanTransitionMapLayer(MapLayerRuntimeState::Unloaded,MapLayerRuntimeState::Loading),"unloaded can load"))return false;if(!Check(!CanTransitionMapLayer(MapLayerRuntimeState::Unloaded,MapLayerRuntimeState::Ready),"cannot skip loading"))return false;if(!Check(CanTransitionMapLayer(MapLayerRuntimeState::Loading,MapLayerRuntimeState::Failed),"layer can fail independently"))return false;if(!Check(CanTransitionMapLayer(MapLayerRuntimeState::Failed,MapLayerRuntimeState::Loading),"failed layer can retry"))return false;MapLayerVisibility v;if(!Check(v.SetVisible(MapLayerKind::Terrain,false),"terrain toggles independently"))return false;std::array<MapRenderPass,kMapRenderPassCount> out{};auto n=BuildMapLayerRenderSchedule(v,out);std::array<MapRenderPass,5> expected{MapRenderPass::ProvinceBase,MapRenderPass::ElevationRelief,MapRenderPass::Hydrography,MapRenderPass::ProvinceBorders,MapRenderPass::PoliticalOverlay};if(!Check(n==expected.size(),"hidden terrain passes omitted"))return false;for(std::size_t i=0;i<expected.size();++i)if(!Check(out[i]==expected[i],"render pass order preserved"))return false;if(!Check(v.SetVisible(MapLayerKind::Province,false),"province visibility toggles"))return false;n=BuildMapLayerRenderSchedule(v,out);for(std::size_t i=0;i<n;++i)if(!Check(out[i]!=MapRenderPass::ProvinceBase&&out[i]!=MapRenderPass::ProvinceBorders,"province toggle hides both passes"))return false;return Check(v.IsVisible(MapLayerKind::Elevation)&&v.IsVisible(MapLayerKind::Hydrography),"other visibility unchanged");}
}
int main(){if(!Descriptors()||!References()||!Budgets()||!LifecycleAndRender())return EXIT_FAILURE;std::cout<<"Five-layer map foundation contract tests passed.\n";return EXIT_SUCCESS;}
