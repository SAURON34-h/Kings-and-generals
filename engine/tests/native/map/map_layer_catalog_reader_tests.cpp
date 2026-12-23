#include "strategos/map/map_layer_catalog_reader.hpp"

#include <algorithm>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace strategos::map;
void U8(std::vector<std::byte>& o,std::uint8_t v){o.push_back(static_cast<std::byte>(v));}
void U16(std::vector<std::byte>& o,std::uint16_t v){U8(o,static_cast<std::uint8_t>(v));U8(o,static_cast<std::uint8_t>(v>>8U));}
void U32(std::vector<std::byte>& o,std::uint32_t v){for(unsigned s=0;s<32U;s+=8U)U8(o,static_cast<std::uint8_t>(v>>s));}
bool Check(bool v,std::string_view m){if(!v)std::cerr<<"FAILED: "<<m<<'\n';return v;}
struct Layer{std::uint8_t kind,flags;std::uint16_t major,minor;std::uint32_t deps;std::string path;};
std::vector<std::byte> Fixture(const std::vector<Layer>& layers={
 {1,1,2,0,0,"province/manifest.bin"},{2,0,1,0,0,"topology/manifest.bin"},{3,0,1,0,0,"elevation/manifest.bin"},{4,0,1,0,4,"terrain/manifest.bin"},{5,0,1,0,1,"political/manifest.bin"}}){
 const std::string map="world",era="medieval-1200",crs="equirectangular-v1";std::vector<std::byte> strings;
 const auto append=[&strings](const std::string& s){const auto off=static_cast<std::uint32_t>(strings.size());for(const unsigned char c:s)U8(strings,c);return std::pair{off,static_cast<std::uint16_t>(s.size())};};
 const auto map_ref=append(map),era_ref=append(era),crs_ref=append(crs);std::vector<std::pair<std::uint32_t,std::uint16_t>> path_refs;for(const auto& l:layers)path_refs.push_back(append(l.path));
 const std::uint32_t records=68U,strings_at=records+static_cast<std::uint32_t>(layers.size()*64U),total=strings_at+static_cast<std::uint32_t>(strings.size());std::vector<std::byte> out;
 for(const char c:std::string_view("STGLYR01"))U8(out,static_cast<std::uint8_t>(c));
 U16(out,1);U16(out,68);U32(out,0);U32(out,static_cast<std::uint32_t>(layers.size()));U32(out,200);U32(out,3);
 U32(out,map_ref.first);U16(out,map_ref.second);U16(out,0);U32(out,era_ref.first);U16(out,era_ref.second);U16(out,0);U32(out,crs_ref.first);U16(out,crs_ref.second);U16(out,0);
 U32(out,records);U32(out,strings_at);U32(out,static_cast<std::uint32_t>(strings.size()));U32(out,total);
 for(std::size_t i=0;i<layers.size();++i){const auto& l=layers[i];U8(out,l.kind);U8(out,l.flags);U16(out,1);U16(out,0);U16(out,l.major);U16(out,l.minor);U32(out,l.deps);U32(out,path_refs[i].first);U16(out,path_refs[i].second);U16(out,0);for(unsigned j=0;j<32U;++j)U8(out,static_cast<std::uint8_t>(j+1U));for(unsigned j=0;j<10U;++j)U8(out,0);}
 out.insert(out.end(),strings.begin(),strings.end());return out;
}
std::array<MapLayerDataFormatSupport,kMapLayerCount> Supports(){return {{{MapLayerKind::Province,2,0},{MapLayerKind::Topology,1,0},{MapLayerKind::Elevation,1,0},{MapLayerKind::Terrain,1,0},{MapLayerKind::Political,1,0}}};}

std::vector<std::byte> HexBytes(std::string_view hex) {
 const auto nibble=[](const char c)->unsigned {
  if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');
  if(c>='a'&&c<='f')return static_cast<unsigned>(c-'a'+10);
  if(c>='A'&&c<='F')return static_cast<unsigned>(c-'A'+10);
  return 0U;
 };
 std::vector<std::byte> bytes;
 if((hex.size()&1U)!=0U)return bytes;
 bytes.reserve(hex.size()/2U);
 for(std::size_t i=0;i<hex.size();i+=2U)
  bytes.push_back(static_cast<std::byte>((nibble(hex[i])<<4U)|nibble(hex[i+1U])));
 return bytes;
}
bool GeneratedProvinceCatalogVector(){
 constexpr std::string_view golden="5354474c59523031010044000000000001000000c8000000010000000000000012000000120000000e000000200000000f00000044000000840000003a000000be00000001010100000002000000000000002f0000000b0000004bcef5bb3375829ae8c433e9c30b1f1dea9d3d7c2d21b27a83d8014022e3f99e0000000000000000000073796e7468657469632d66697874757265736f7267616e69632d3230302d76316c6f63616c2d706c616e61722d76316d61702e7374676d617032";
 const auto bytes=HexBytes(golden);
 const std::array<MapLayerDataFormatSupport,1> support{{{MapLayerKind::Province,2,0}}};
 StgLayerCatalog catalog;
 const auto result=StgLayerCatalogReader::Read(bytes,support,catalog);
 if(!Check(bytes.size()==190U,"generated Province catalog golden vector is 190 bytes"))return false;
 if(!Check(result.ok(),"catalog generator golden bytes parse in native reader"))return false;
 return Check(catalog.map_set_id=="synthetic-fixtures"&&
  catalog.era_map_id=="organic-200-v1"&&catalog.era_map_revision==1U&&
  catalog.coordinate_reference_id=="local-planar-v1"&&catalog.province_count==200U&&
  catalog.layers.size()==1U&&catalog.layers[0].required&&
  catalog.layers[0].manifest_path=="map.stgmap2"&&
  catalog.layers[0].descriptor.data_format_major==2U,
  "generated catalog identity and Province descriptor retained");
}

bool Valid(){auto bytes=Fixture();StgLayerCatalog c;const auto r=StgLayerCatalogReader::Read(bytes,Supports(),c);return Check(r.ok(),"valid catalog loads")&&Check(c.layers.size()==5,"five descriptors parsed")&&Check(c.era_map_revision==3,"era-map revision parsed")&&Check(c.layers[1].manifest_path=="topology/manifest.bin","Topology layer path parsed")&&Check(c.layers[3].dependencies==4U,"Terrain depends on Elevation")&&Check(c.layers[0].required,"Province is required");}
bool Versions(){auto bytes=Fixture();bytes[68U+3U*64U+6U]=std::byte{2};StgLayerCatalog c;auto r=StgLayerCatalogReader::Read(bytes,Supports(),c);if(!Check(r.code==StgLayerCatalogCode::kLayerSetRejected,"unsupported layer major rejected"))return false;if(!Check(r.layer_error==MapLayerValidationError::UnsupportedDataFormatVersion,"layer version error returned"))return false;bytes=Fixture();bytes[8]=std::byte{2};return Check(StgLayerCatalogReader::Read(bytes,Supports(),c).code==StgLayerCatalogCode::kUnsupportedVersion,"unsupported catalog version rejected");}
bool Paths(){
 StgLayerCatalog c;
 for(const std::string p:{"/absolute/file.bin","C:/absolute/file.bin","chunks/../outside.bin","chunks//empty.bin","chunks/./file.bin","chunks\\\\bad.bin"}){
  auto b=Fixture({{1,1,2,0,0,"province.bin"},{2,0,1,0,0,p}});
  if(!Check(StgLayerCatalogReader::Read(b,Supports(),c).code==StgLayerCatalogCode::kInvalidPath,"unsafe path rejected"))return false;
 }
 std::string nul_path="chunks/";nul_path.push_back('\0');nul_path+="hidden.bin";
 auto nul=Fixture({{1,1,2,0,0,"province.bin"},{2,0,1,0,0,nul_path}});
 if(!Check(StgLayerCatalogReader::Read(nul,Supports(),c).code==StgLayerCatalogCode::kInvalidPath,"embedded NUL path rejected"))return false;
 auto dup=Fixture({{1,1,2,0,0,"same.bin"},{2,0,1,0,0,"same.bin"}});
 return Check(StgLayerCatalogReader::Read(dup,Supports(),c).code==StgLayerCatalogCode::kInvalidPath,"duplicate path rejected");
}
bool DependenciesAndDigest(){StgLayerCatalog c;auto missing=Fixture({{1,1,2,0,0,"province.bin"},{2,0,1,0,16,"topology.bin"}});if(!Check(StgLayerCatalogReader::Read(missing,Supports(),c).code==StgLayerCatalogCode::kInvalidDependencies,"missing dependency rejected"))return false;auto cycle=Fixture({{1,1,2,0,2,"province.bin"},{2,0,1,0,1,"topology.bin"}});if(!Check(StgLayerCatalogReader::Read(cycle,Supports(),c).code==StgLayerCatalogCode::kInvalidDependencies,"dependency cycle rejected"))return false;auto zero=Fixture();const std::size_t digest=68U+22U;for(std::size_t i=0;i<32U;++i)zero[digest+i]=std::byte{0};return Check(StgLayerCatalogReader::Read(zero,Supports(),c).code==StgLayerCatalogCode::kInvalidDigest,"zero digest rejected");}
bool Truncation(){
 auto b=Fixture();StgLayerCatalog c;c.map_set_id="sentinel";
 auto short_bytes=b;short_bytes.pop_back();const auto shorter=static_cast<std::uint32_t>(short_bytes.size());
 for(unsigned i=0;i<4U;++i)short_bytes[64U+i]=static_cast<std::byte>(static_cast<std::uint8_t>(shorter>>(8U*i)));
 auto short_data=std::span<const std::byte>(short_bytes);
 if(!Check(StgLayerCatalogReader::Read(short_data,Supports(),c).code==StgLayerCatalogCode::kInvalidSectionLayout,"truncated string table rejected"))return false;
 if(!Check(c.map_set_id=="sentinel","failed parse preserves destination"))return false;
 b=Fixture();b[52]=std::byte{0xFF};
 if(!Check(StgLayerCatalogReader::Read(b,Supports(),c).code==StgLayerCatalogCode::kInvalidSectionLayout,"bad section offset rejected"))return false;
 b=Fixture();for(std::size_t i=52;i<56U;++i)b[i]=std::byte{0xFF};
 return Check(StgLayerCatalogReader::Read(b,Supports(),c).code==StgLayerCatalogCode::kInvalidSectionLayout,"overflowing record offset rejected");
}
bool MutationCorpus(){
 const auto original=Fixture();
 for(std::size_t offset=0;offset<original.size();++offset){
  for(unsigned bit=0;bit<8U;++bit){
   auto mutated=original;mutated[offset]^=static_cast<std::byte>(1U<<bit);
   StgLayerCatalog destination;destination.map_set_id="sentinel";
   const auto result=StgLayerCatalogReader::Read(mutated,Supports(),destination);
   if(!result.ok()){
    if(!Check(destination.map_set_id=="sentinel","failed mutation preserves destination"))return false;
   }else{
    const bool has_required_province=std::any_of(destination.layers.begin(),destination.layers.end(),[](const StgLayerCatalogEntry& e){return e.descriptor.kind==MapLayerKind::Province&&e.required;});
    if(!Check(has_required_province,"accepted mutation retains required Province"))return false;
   }
  }
 }
 return true;
}
}  // namespace
int main(){if(!GeneratedProvinceCatalogVector()||!Valid()||!Versions()||!Paths()||!DependenciesAndDigest()||!Truncation()||!MutationCorpus())return EXIT_FAILURE;std::cout<<"STGLYR01 catalog reader tests passed.\n";return EXIT_SUCCESS;}
