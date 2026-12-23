#include "strategos/map/map_layer_catalog_reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace strategos::map {
namespace {
constexpr std::uint16_t kCatalogVersion=1;
constexpr std::uint32_t kMaximumProvinces=4'000'000U;
constexpr std::uint32_t kKnownLayerMask=(1U<<kMapLayerCount)-1U;
bool ValidIdentity(std::string_view value) noexcept{if(value.empty()||value.size()>128U)return false;for(const unsigned char c:value)if(c<0x20U||c==0x7FU)return false;return true;}
void U8(std::vector<std::byte>& out,std::uint8_t value){out.push_back(static_cast<std::byte>(value));}
void U16(std::vector<std::byte>& out,std::uint16_t value){U8(out,static_cast<std::uint8_t>(value));U8(out,static_cast<std::uint8_t>(value>>8U));}
void U32(std::vector<std::byte>& out,std::uint32_t value){for(unsigned shift=0;shift<32U;shift+=8U)U8(out,static_cast<std::uint8_t>(value>>shift));}
std::pair<std::uint32_t,std::uint16_t> AppendString(std::vector<std::byte>& out,std::string_view value){const auto offset=static_cast<std::uint32_t>(out.size());for(const unsigned char c:value)U8(out,c);return {offset,static_cast<std::uint16_t>(value.size())};}
bool Visit(std::size_t index,const std::array<const StgLayerCatalogEntry*,kMapLayerCount>& entries,std::array<std::uint8_t,kMapLayerCount>& state) noexcept{if(state[index]==1U)return false;if(state[index]==2U)return true;state[index]=1U;const auto* entry=entries[index];if(entry!=nullptr)for(std::size_t dep=0;dep<kMapLayerCount;++dep)if((entry->dependencies&(1U<<dep))!=0U&&!Visit(dep,entries,state))return false;state[index]=2U;return true;}
}  // namespace
StgLayerCatalogResult StgLayerCatalogWriter::Write(const StgLayerCatalog& catalog,std::span<const MapLayerDataFormatSupport> supported_formats,std::vector<std::byte>& destination){
 if(!ValidIdentity(catalog.map_set_id)||!ValidIdentity(catalog.era_map_id)||!ValidIdentity(catalog.coordinate_reference_id)||catalog.era_map_revision==0U)return {StgLayerCatalogCode::kInvalidIdentity,MapLayerValidationError::None,0};
 if(catalog.province_count==0U||catalog.province_count>kMaximumProvinces||catalog.layers.empty()||catalog.layers.size()>kMapLayerCount)return {StgLayerCatalogCode::kInvalidHeader,MapLayerValidationError::None,0};
 std::array<const StgLayerCatalogEntry*,kMapLayerCount> ordered{};std::array<std::string_view,kMapLayerCount> paths{};std::array<MapLayerDescriptor,kMapLayerCount> descriptors{};std::size_t path_count=0;bool province_required=false;std::uint32_t present=0;
 for(std::size_t i=0;i<catalog.layers.size();++i){const auto& entry=catalog.layers[i];const auto raw=static_cast<std::uint8_t>(entry.descriptor.kind);if(raw==0U||raw>kMapLayerCount)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};const auto index=static_cast<std::size_t>(raw-1U);if(ordered[index]!=nullptr)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};if(entry.descriptor.map_set_id!=catalog.map_set_id||entry.descriptor.era_map_id!=catalog.era_map_id||entry.descriptor.coordinate_reference_id!=catalog.coordinate_reference_id||entry.descriptor.era_map_revision!=catalog.era_map_revision||entry.descriptor.province_count!=catalog.province_count||entry.descriptor.descriptor_schema_major==0U)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};if(!IsSafeLayerRelativePath(entry.manifest_path))return {StgLayerCatalogCode::kInvalidPath,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};for(std::size_t j=0;j<path_count;++j)if(paths[j]==entry.manifest_path)return {StgLayerCatalogCode::kInvalidPath,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};paths[path_count++]=entry.manifest_path;if(std::all_of(entry.content_sha256.begin(),entry.content_sha256.end(),[](std::byte b){return b==std::byte{0};}))return {StgLayerCatalogCode::kInvalidDigest,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};ordered[index]=&entry;present|=1U<<index;if(entry.descriptor.kind==MapLayerKind::Province)province_required=entry.required;}
 if(ordered[0]==nullptr||!province_required)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,0};
 for(std::size_t i=0;i<kMapLayerCount;++i)if(ordered[i]!=nullptr){const auto deps=ordered[i]->dependencies;if((deps&~kKnownLayerMask)!=0U||(deps&(1U<<i))!=0U||(deps&~present)!=0U)return {StgLayerCatalogCode::kInvalidDependencies,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};}
 std::array<std::uint8_t,kMapLayerCount> state{};for(std::size_t i=0;i<kMapLayerCount;++i)if(ordered[i]!=nullptr&&!Visit(i,ordered,state))return {StgLayerCatalogCode::kInvalidDependencies,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};
 std::size_t descriptor_count=0;for(std::size_t i=0;i<kMapLayerCount;++i)if(ordered[i]!=nullptr)descriptors[descriptor_count++]=ordered[i]->descriptor;
 const auto validation=ValidateMapLayerSet(std::span<const MapLayerDescriptor>(descriptors).first(descriptor_count),supported_formats);if(!validation.ok())return {StgLayerCatalogCode::kLayerSetRejected,validation.error,0};
 std::vector<std::byte> strings;const auto map_ref=AppendString(strings,catalog.map_set_id);const auto era_ref=AppendString(strings,catalog.era_map_id);const auto crs_ref=AppendString(strings,catalog.coordinate_reference_id);std::array<std::pair<std::uint32_t,std::uint16_t>,kMapLayerCount> path_refs{};for(std::size_t i=0;i<kMapLayerCount;++i)if(ordered[i]!=nullptr)path_refs[i]=AppendString(strings,ordered[i]->manifest_path);
 const std::uint32_t count=static_cast<std::uint32_t>(catalog.layers.size());const std::uint32_t records_offset=static_cast<std::uint32_t>(kStgLayerCatalogHeaderBytes);const std::uint32_t strings_offset=records_offset+count*static_cast<std::uint32_t>(kStgLayerCatalogRecordBytes);if(strings.size()>std::numeric_limits<std::uint32_t>::max()||static_cast<std::uint64_t>(strings_offset)+strings.size()>kStgLayerCatalogMaximumBytes)return {StgLayerCatalogCode::kOutputTooLarge,MapLayerValidationError::None,0};const auto strings_size=static_cast<std::uint32_t>(strings.size());const auto total_size=strings_offset+strings_size;
 std::vector<std::byte> output;output.reserve(total_size);for(const char c:std::string_view("STGLYR01"))U8(output,static_cast<std::uint8_t>(c));U16(output,kCatalogVersion);U16(output,static_cast<std::uint16_t>(kStgLayerCatalogHeaderBytes));U32(output,0);U32(output,count);U32(output,catalog.province_count);U32(output,catalog.era_map_revision);U32(output,map_ref.first);U16(output,map_ref.second);U16(output,0);U32(output,era_ref.first);U16(output,era_ref.second);U16(output,0);U32(output,crs_ref.first);U16(output,crs_ref.second);U16(output,0);U32(output,records_offset);U32(output,strings_offset);U32(output,strings_size);U32(output,total_size);
 for(std::size_t i=0;i<kMapLayerCount;++i){const auto* entry=ordered[i];if(entry==nullptr)continue;U8(output,static_cast<std::uint8_t>(entry->descriptor.kind));U8(output,static_cast<std::uint8_t>(entry->required?1U:0U));U16(output,entry->descriptor.descriptor_schema_major);U16(output,entry->descriptor.descriptor_schema_minor);U16(output,entry->descriptor.data_format_major);U16(output,entry->descriptor.data_format_minor);U32(output,entry->dependencies);U32(output,path_refs[i].first);U16(output,path_refs[i].second);U16(output,0);output.insert(output.end(),entry->content_sha256.begin(),entry->content_sha256.end());for(unsigned j=0;j<10U;++j)U8(output,0);}
 output.insert(output.end(),strings.begin(),strings.end());if(output.size()!=total_size)return {StgLayerCatalogCode::kInvalidSectionLayout,MapLayerValidationError::None,0};destination=std::move(output);return {};
}
}  // namespace strategos::map
