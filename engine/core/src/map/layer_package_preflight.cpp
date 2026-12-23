#include "strategos/map/layer_package_preflight.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace strategos::map {
namespace {
bool KnownLayer(const MapLayerKind kind) noexcept {const auto raw=static_cast<std::uint8_t>(kind);return raw>=1U&&raw<=kMapLayerCount;}
const LayerPayloadLimit* FindLimit(const MapLayerKind kind,std::span<const LayerPayloadLimit> limits) noexcept {for(const auto& limit:limits)if(limit.kind==kind)return &limit;return nullptr;}
}
LayerPackagePreflightResult PreflightLayerPackage(const StgLayerCatalog& catalog,std::span<const LayerPayloadLimit> limits,LayerPayloadSource& source) noexcept {
 LayerPackagePreflightResult result;
 if(catalog.layers.empty()||catalog.layers.size()>kMapLayerCount||catalog.map_set_id.empty()||catalog.era_map_id.empty()||catalog.coordinate_reference_id.empty()||catalog.era_map_revision==0U||catalog.province_count==0U)return result;
 std::array<bool,kMapLayerCount> seen_layers{},seen_limits{};std::array<std::string_view,kMapLayerCount> seen_paths{};std::size_t path_count=0;bool province_required=false;
 for(const auto& limit:limits){if(!KnownLayer(limit.kind))return {LayerPackagePreflightCode::kInvalidLimits};const auto index=static_cast<std::size_t>(static_cast<std::uint8_t>(limit.kind)-1U);if(seen_limits[index])return {LayerPackagePreflightCode::kInvalidLimits};seen_limits[index]=true;}
 for(const auto& entry:catalog.layers){if(!KnownLayer(entry.descriptor.kind))return {LayerPackagePreflightCode::kInvalidCatalog};const auto index=static_cast<std::size_t>(static_cast<std::uint8_t>(entry.descriptor.kind)-1U);if(seen_layers[index])return {LayerPackagePreflightCode::kInvalidCatalog};seen_layers[index]=true;if(entry.descriptor.map_set_id!=catalog.map_set_id||entry.descriptor.era_map_id!=catalog.era_map_id||entry.descriptor.era_map_revision!=catalog.era_map_revision||entry.descriptor.coordinate_reference_id!=catalog.coordinate_reference_id||entry.descriptor.province_count!=catalog.province_count)return {LayerPackagePreflightCode::kInvalidCatalog};if(FindLimit(entry.descriptor.kind,limits)==nullptr)return {LayerPackagePreflightCode::kInvalidLimits};if(!IsSafeLayerRelativePath(entry.manifest_path))return {LayerPackagePreflightCode::kUnsafePath};for(std::size_t path_index=0;path_index<path_count;++path_index)if(seen_paths[path_index]==entry.manifest_path)return {LayerPackagePreflightCode::kInvalidCatalog};seen_paths[path_count++]=entry.manifest_path;if(entry.descriptor.kind==MapLayerKind::Province)province_required=entry.required;}
 if(!seen_layers[0]||!province_required)return {LayerPackagePreflightCode::kInvalidCatalog};
 result.layer_count=static_cast<std::uint8_t>(catalog.layers.size());
 for(std::size_t i=0;i<catalog.layers.size();++i){
  const auto& entry=catalog.layers[i];auto& layer_result=result.layers[i];layer_result.kind=entry.descriptor.kind;
  LayerPayloadStream* stream=source.Open(entry.manifest_path);
  if(stream==nullptr){layer_result.status=entry.required?LayerPackageLayerStatus::kRequiredUnavailable:LayerPackageLayerStatus::kOptionalUnavailable;if(entry.required){result.code=LayerPackagePreflightCode::kRequiredLayerUnavailable;return result;}continue;}
  const auto* limit=FindLimit(entry.descriptor.kind,limits);const auto verified=VerifyLayerPayloadDigest(*stream,entry.content_sha256,limit->maximum_bytes);source.Close(*stream);
  layer_result.verification_code=verified.code;layer_result.bytes_verified=verified.bytes_hashed;
  if(!verified.ok()){layer_result.status=entry.required?LayerPackageLayerStatus::kRequiredRejected:LayerPackageLayerStatus::kOptionalRejected;if(entry.required){result.code=LayerPackagePreflightCode::kRequiredLayerVerificationFailed;return result;}continue;}
  layer_result.status=LayerPackageLayerStatus::kVerified;
 }
 result.code=LayerPackagePreflightCode::kReady;return result;
}
}  // namespace strategos::map
