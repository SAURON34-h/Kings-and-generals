#include "strategos/map/map_layer_descriptor.hpp"
#include <array>
namespace strategos::map {
namespace {
bool Known(MapLayerKind k) noexcept { switch(k){case MapLayerKind::Province:case MapLayerKind::Elevation:case MapLayerKind::Terrain:case MapLayerKind::Hydrography:case MapLayerKind::Political:return true;}return false; }
std::size_t Index(MapLayerKind k) noexcept { return static_cast<std::size_t>(k)-1U; }
}
MapLayerValidationResult ValidateMapLayerSet(std::span<const MapLayerDescriptor> ds) noexcept {
 if(ds.empty()||ds.size()>kMapLayerCount)return {MapLayerValidationError::InvalidLayerCount};
 const auto& id=ds.front();std::array<bool,kMapLayerCount> seen{};
 for(const auto& d:ds){
  if(d.descriptor_schema_major!=1U)return {MapLayerValidationError::UnsupportedDescriptorSchema};
  if(d.map_set_id.empty()||d.era_map_id.empty()||d.coordinate_reference_id.empty()||d.era_map_revision==0U||d.province_count==0U||d.data_format_major==0U)return {MapLayerValidationError::InvalidDescriptor};
  if(!Known(d.kind))return {MapLayerValidationError::UnknownLayerKind};
  const auto i=Index(d.kind);if(seen[i])return {MapLayerValidationError::DuplicateLayerKind};seen[i]=true;
  if(d.map_set_id!=id.map_set_id||d.era_map_id!=id.era_map_id||d.era_map_revision!=id.era_map_revision||d.coordinate_reference_id!=id.coordinate_reference_id||d.province_count!=id.province_count)return {MapLayerValidationError::InconsistentMapIdentity};
 }
 if(!seen[Index(MapLayerKind::Province)])return {MapLayerValidationError::MissingProvinceLayer};return {};
}
MapLayerValidationResult ValidateProvinceReferences(const MapLayerDescriptor& p,std::string_view era,std::span<const std::uint32_t> ids) noexcept {
 if(p.kind!=MapLayerKind::Province)return {MapLayerValidationError::WrongReferenceLayer};
 if(p.era_map_id.empty()||p.province_count==0U)return {MapLayerValidationError::InvalidDescriptor};
 if(era!=p.era_map_id)return {MapLayerValidationError::CrossEraReference};
 for(auto id:ids) {
  if(id>=p.province_count) return {MapLayerValidationError::ProvinceIdOutOfRange};
 }
 return {};
}
}
