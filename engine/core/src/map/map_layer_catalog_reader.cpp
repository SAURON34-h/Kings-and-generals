#include "strategos/map/map_layer_catalog_reader.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <set>
#include <string_view>
#include <utility>

namespace strategos::map {
namespace {
constexpr std::uint16_t kFormatVersion=1;
constexpr std::uint32_t kMaximumProvinces=4'000'000U;
constexpr std::uint32_t kKnownLayerMask=(1U<<kMapLayerCount)-1U;
constexpr std::uint16_t kMaximumIdentityBytes=128;
constexpr std::uint16_t kMaximumPathBytes=1024;
class Reader final {
public:
 explicit Reader(std::span<const std::byte> bytes):bytes_(bytes){}
 bool U8(std::uint8_t& out) noexcept{return Unsigned(out,1);}
 bool U16(std::uint16_t& out) noexcept{return Unsigned(out,2);}
 bool U32(std::uint32_t& out) noexcept{return Unsigned(out,4);}
 bool Seek(std::size_t p) noexcept{if(p>bytes_.size())return false;offset_=p;return true;}
 bool ZeroBytes(std::size_t n) noexcept{if(offset_>bytes_.size()||n>bytes_.size()-offset_)return false;for(std::size_t i=0;i<n;++i)if(bytes_[offset_+i]!=std::byte{0})return false;offset_+=n;return true;}
 bool Copy(std::span<std::byte> out) noexcept{if(offset_>bytes_.size()||out.size()>bytes_.size()-offset_)return false;std::copy_n(bytes_.begin()+static_cast<std::ptrdiff_t>(offset_),out.size(),out.begin());offset_+=out.size();return true;}
 bool Magic(const char* expected,std::size_t n) noexcept{if(offset_>bytes_.size()||n>bytes_.size()-offset_)return false;const bool ok=std::memcmp(bytes_.data()+offset_,expected,n)==0;if(ok)offset_+=n;return ok;}
private:
 template<typename T> bool Unsigned(T& out,std::size_t n) noexcept{if(offset_>bytes_.size()||n>bytes_.size()-offset_)return false;std::uint64_t value=0;for(std::size_t i=0;i<n;++i)value|=static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes_[offset_+i]))<<(8U*i);offset_+=n;out=static_cast<T>(value);return true;}
 std::span<const std::byte> bytes_;std::size_t offset_=0;
};
bool ValidIdentity(const std::string& s) noexcept{if(s.empty()||s.size()>kMaximumIdentityBytes)return false;for(const unsigned char c:s)if(c<0x20U||c==0x7FU)return false;return true;}
bool SafeRelativePath(const std::string_view path) noexcept{
 if(path.empty()||path.size()>kMaximumPathBytes||path.front()=='/'||path.find('\\')!=std::string::npos||path.find('\0')!=std::string::npos||path.find(':')!=std::string::npos)return false;
 std::size_t start=0;while(start<=path.size()){const std::size_t end=path.find('/',start);const std::string_view part(path.data()+start,(end==std::string::npos?path.size():end)-start);if(part.empty()||part=="."||part=="..")return false;if(end==std::string::npos)break;start=end+1U;}return true;
}
bool ReadString(std::span<const std::byte> bytes,std::size_t strings_offset,std::uint32_t rel,std::uint16_t len,std::uint32_t strings_size,std::string& out){
 if(len==0U||rel>strings_size||len>strings_size-rel)return false;
 const std::size_t begin=strings_offset+rel;
 if(begin>bytes.size()||len>bytes.size()-begin)return false;
 out.clear();out.reserve(len);
 for(std::size_t i=0;i<len;++i)out.push_back(static_cast<char>(std::to_integer<unsigned char>(bytes[begin+i])));
 return true;
}
bool Visit(std::size_t index,const std::array<const StgLayerCatalogEntry*,kMapLayerCount>& by_kind,std::array<std::uint8_t,kMapLayerCount>& state) noexcept{
 if(state[index]==1U)return false;
 if(state[index]==2U)return true;
 state[index]=1U;
 const auto* entry=by_kind[index];
 if(entry!=nullptr){for(std::size_t dep=0;dep<kMapLayerCount;++dep){if((entry->dependencies&(1U<<dep))!=0U&&!Visit(dep,by_kind,state))return false;}}
 state[index]=2U;
 return true;
}
StgLayerCatalogResult ValidateDependencies(const std::vector<StgLayerCatalogEntry>& layers) noexcept{
 std::array<const StgLayerCatalogEntry*,kMapLayerCount> by_kind{};std::uint32_t present=0;
 for(const auto& layer:layers){const auto raw=static_cast<std::uint8_t>(layer.descriptor.kind);if(raw==0U||raw>kMapLayerCount)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,0};const auto i=static_cast<std::size_t>(raw-1U);by_kind[i]=&layer;present|=1U<<i;}
 for(std::size_t i=0;i<layers.size();++i){const auto kind=static_cast<std::size_t>(layers[i].descriptor.kind)-1U;const auto deps=layers[i].dependencies;if((deps&~kKnownLayerMask)!=0U||(deps&(1U<<kind))!=0U||(deps&~present)!=0U)return {StgLayerCatalogCode::kInvalidDependencies,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};}
 std::array<std::uint8_t,kMapLayerCount> state{};for(std::size_t i=0;i<kMapLayerCount;++i)if(by_kind[i]!=nullptr&&!Visit(i,by_kind,state))return {StgLayerCatalogCode::kInvalidDependencies,MapLayerValidationError::None,static_cast<std::uint32_t>(i)};return {};
}
}  // namespace

bool IsSafeLayerRelativePath(const std::string_view path) noexcept { return SafeRelativePath(path); }

StgLayerCatalogResult StgLayerCatalogReader::Read(std::span<const std::byte> bytes,std::span<const MapLayerDataFormatSupport> supported_formats,StgLayerCatalog& destination){
 if(bytes.size()<kStgLayerCatalogHeaderBytes||bytes.size()>kStgLayerCatalogMaximumBytes)return {StgLayerCatalogCode::kInvalidHeader,MapLayerValidationError::None,0};
 Reader r(bytes);if(!r.Magic("STGLYR01",8U))return {StgLayerCatalogCode::kInvalidMagic,MapLayerValidationError::None,0};
 std::uint16_t version=0,header_bytes=0,map_len=0,era_len=0,crs_len=0,res_a=0,res_b=0,res_c=0;
 std::uint32_t flags=0,count=0,province_count=0,era_revision=0,map_off=0,era_off=0,crs_off=0,records_off=0,strings_off=0,strings_size=0,total_size=0;
 if(!r.U16(version)||!r.U16(header_bytes)||!r.U32(flags)||!r.U32(count)||!r.U32(province_count)||!r.U32(era_revision)||!r.U32(map_off)||!r.U16(map_len)||!r.U16(res_a)||!r.U32(era_off)||!r.U16(era_len)||!r.U16(res_b)||!r.U32(crs_off)||!r.U16(crs_len)||!r.U16(res_c)||!r.U32(records_off)||!r.U32(strings_off)||!r.U32(strings_size)||!r.U32(total_size))return {StgLayerCatalogCode::kTruncatedData,MapLayerValidationError::None,0};
 if(version!=kFormatVersion)return {StgLayerCatalogCode::kUnsupportedVersion,MapLayerValidationError::None,0};
 if(header_bytes!=kStgLayerCatalogHeaderBytes||flags!=0U||res_a!=0U||res_b!=0U||res_c!=0U||count==0U||count>kMapLayerCount||province_count==0U||province_count>kMaximumProvinces||era_revision==0U||total_size!=bytes.size())return {StgLayerCatalogCode::kInvalidHeader,MapLayerValidationError::None,0};
 if(records_off!=kStgLayerCatalogHeaderBytes)return {StgLayerCatalogCode::kInvalidSectionLayout,MapLayerValidationError::None,0};
 const std::size_t records_bytes=static_cast<std::size_t>(count)*kStgLayerCatalogRecordBytes;
 if(records_bytes>bytes.size()-records_off)return {StgLayerCatalogCode::kInvalidSectionLayout,MapLayerValidationError::None,0};
 const std::size_t records_end=static_cast<std::size_t>(records_off)+records_bytes;
 if(strings_off!=records_end||strings_off>bytes.size()||strings_size!=bytes.size()-strings_off)return {StgLayerCatalogCode::kInvalidSectionLayout,MapLayerValidationError::None,0};
 StgLayerCatalog parsed;parsed.era_map_revision=era_revision;parsed.province_count=province_count;
 if(!ReadString(bytes,strings_off,map_off,map_len,strings_size,parsed.map_set_id)||!ReadString(bytes,strings_off,era_off,era_len,strings_size,parsed.era_map_id)||!ReadString(bytes,strings_off,crs_off,crs_len,strings_size,parsed.coordinate_reference_id)||!ValidIdentity(parsed.map_set_id)||!ValidIdentity(parsed.era_map_id)||!ValidIdentity(parsed.coordinate_reference_id))return {StgLayerCatalogCode::kInvalidIdentity,MapLayerValidationError::None,0};
 parsed.layers.reserve(count);std::set<std::string> paths;std::uint8_t previous_kind=0;
 for(std::uint32_t i=0;i<count;++i){
  if(!r.Seek(records_off+static_cast<std::size_t>(i)*kStgLayerCatalogRecordBytes))return {StgLayerCatalogCode::kInvalidSectionLayout,MapLayerValidationError::None,i};
  std::uint8_t kind=0,record_flags=0;std::uint16_t schema_major=0,schema_minor=0,data_major=0,data_minor=0,path_len=0,reserved=0;std::uint32_t deps=0,path_off=0;
  if(!r.U8(kind)||!r.U8(record_flags)||!r.U16(schema_major)||!r.U16(schema_minor)||!r.U16(data_major)||!r.U16(data_minor)||!r.U32(deps)||!r.U32(path_off)||!r.U16(path_len)||!r.U16(reserved))return {StgLayerCatalogCode::kTruncatedData,MapLayerValidationError::None,i};
  if(kind<1U||kind>kMapLayerCount||kind<=previous_kind||(record_flags&0xFEU)!=0U||reserved!=0U||path_len==0U||path_len>kMaximumPathBytes)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,i};
  previous_kind=kind;
  StgLayerCatalogEntry entry;entry.descriptor.kind=static_cast<MapLayerKind>(kind);entry.descriptor.descriptor_schema_major=schema_major;entry.descriptor.descriptor_schema_minor=schema_minor;entry.descriptor.map_set_id=parsed.map_set_id;entry.descriptor.era_map_id=parsed.era_map_id;entry.descriptor.era_map_revision=era_revision;entry.descriptor.coordinate_reference_id=parsed.coordinate_reference_id;entry.descriptor.data_format_major=data_major;entry.descriptor.data_format_minor=data_minor;entry.descriptor.province_count=province_count;entry.required=(record_flags&1U)!=0U;entry.dependencies=deps;
  if(!ReadString(bytes,strings_off,path_off,path_len,strings_size,entry.manifest_path)||!IsSafeLayerRelativePath(entry.manifest_path)||!paths.insert(entry.manifest_path).second)return {StgLayerCatalogCode::kInvalidPath,MapLayerValidationError::None,i};
  if(!r.Copy(entry.content_sha256))return {StgLayerCatalogCode::kTruncatedData,MapLayerValidationError::None,i};
  if(std::all_of(entry.content_sha256.begin(),entry.content_sha256.end(),[](const std::byte v){return v==std::byte{0};}))return {StgLayerCatalogCode::kInvalidDigest,MapLayerValidationError::None,i};
  if(!r.ZeroBytes(10U))return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,i};
  parsed.layers.push_back(std::move(entry));
 }
 if(parsed.layers.front().descriptor.kind!=MapLayerKind::Province||!parsed.layers.front().required)return {StgLayerCatalogCode::kInvalidLayerRecord,MapLayerValidationError::None,0};
 const auto dep_result=ValidateDependencies(parsed.layers);if(!dep_result.ok())return dep_result;
 std::vector<MapLayerDescriptor> descriptors;descriptors.reserve(parsed.layers.size());for(const auto& layer:parsed.layers)descriptors.push_back(layer.descriptor);
 const auto validation=ValidateMapLayerSet(descriptors,supported_formats);if(!validation.ok())return {StgLayerCatalogCode::kLayerSetRejected,validation.error,0};
 destination=std::move(parsed);return {};
}
}  // namespace strategos::map
