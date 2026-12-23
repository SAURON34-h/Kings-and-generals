#include "strategos/map/map_layer_catalog_reader.hpp"
#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace strategos::map;
bool Check(bool v,std::string_view m){if(!v)std::cerr<<"FAILED: "<<m<<'\n';return v;}
std::vector<std::byte> Bytes(std::string_view s){std::vector<std::byte> v;v.reserve(s.size());for(const unsigned char c:s)v.push_back(static_cast<std::byte>(c));return v;}
void U8(std::vector<std::byte>& out,std::uint8_t v){out.push_back(static_cast<std::byte>(v));}
void U16(std::vector<std::byte>& out,std::uint16_t v){U8(out,static_cast<std::uint8_t>(v));U8(out,static_cast<std::uint8_t>(v>>8U));}
void U32(std::vector<std::byte>& out,std::uint32_t v){for(unsigned shift=0;shift<32U;shift+=8U)U8(out,static_cast<std::uint8_t>(v>>shift));}

StgLayerCatalog MakeCatalog(){StgLayerCatalog c;c.map_set_id="world";c.era_map_id="medieval-1200";c.coordinate_reference_id="equirectangular-v1";c.era_map_revision=7;c.province_count=200;const auto add=[&](MapLayerKind kind,bool required,std::uint32_t deps,std::string path,std::string payload,std::uint16_t data_major){StgLayerCatalogEntry e;e.descriptor.kind=kind;e.descriptor.descriptor_schema_major=1;e.descriptor.descriptor_schema_minor=0;e.descriptor.data_format_major=data_major;e.descriptor.data_format_minor=0;e.descriptor.map_set_id=c.map_set_id;e.descriptor.era_map_id=c.era_map_id;e.descriptor.era_map_revision=c.era_map_revision;e.descriptor.coordinate_reference_id=c.coordinate_reference_id;e.descriptor.province_count=c.province_count;e.required=required;e.dependencies=deps;e.manifest_path=std::move(path);e.content_sha256=ComputeSha256(Bytes(payload));c.layers.push_back(std::move(e));};add(MapLayerKind::Political,false,1,"political/data.bin","political",1);add(MapLayerKind::Terrain,false,4,"terrain/data.bin","terrain",1);add(MapLayerKind::Province,true,0,"province/data.bin","province",2);add(MapLayerKind::Topology,false,0,"topology/data.bin","topology",1);add(MapLayerKind::Elevation,false,0,"elevation/data.bin","elevation",1);return c;}
std::array<MapLayerDataFormatSupport,kMapLayerCount> Supports(){return {{{MapLayerKind::Province,2,0},{MapLayerKind::Topology,1,0},{MapLayerKind::Elevation,1,0},{MapLayerKind::Terrain,1,0},{MapLayerKind::Political,1,0}}};}
bool GoldenByteVector(){
 StgLayerCatalog catalog;catalog.map_set_id="world";catalog.era_map_id="medieval-1200";catalog.coordinate_reference_id="equirectangular-v1";catalog.era_map_revision=7;catalog.province_count=200;
 StgLayerCatalogEntry entry;entry.descriptor.kind=MapLayerKind::Province;entry.descriptor.descriptor_schema_major=1;entry.descriptor.descriptor_schema_minor=0;entry.descriptor.data_format_major=2;entry.descriptor.data_format_minor=0;entry.descriptor.map_set_id=catalog.map_set_id;entry.descriptor.era_map_id=catalog.era_map_id;entry.descriptor.era_map_revision=catalog.era_map_revision;entry.descriptor.coordinate_reference_id=catalog.coordinate_reference_id;entry.descriptor.province_count=catalog.province_count;entry.required=true;entry.manifest_path="province/data.bin";
 const std::array<std::uint8_t,32> digest={0x77,0x88,0x87,0x2d,0xe5,0xb9,0x57,0xdb,0xd1,0x70,0x66,0x79,0xc6,0xa1,0x51,0x11,0x01,0x5f,0xdd,0x82,0x27,0xa9,0xbc,0xf5,0xc8,0x95,0xad,0x5b,0xbc,0x2b,0x4a,0x8d};
 for(std::size_t i=0;i<digest.size();++i)entry.content_sha256[i]=static_cast<std::byte>(digest[i]);
 catalog.layers.push_back(entry);
 const auto support=Supports();std::vector<std::byte> actual;
 if(!Check(StgLayerCatalogWriter::Write(catalog,support,actual).ok(),"golden catalog writes"))return false;
 std::vector<std::byte> expected;
 for(const char c:std::string_view("STGLYR01"))U8(expected,static_cast<std::uint8_t>(c));
 U16(expected,1);U16(expected,68);U32(expected,0);U32(expected,1);U32(expected,200);U32(expected,7);
 U32(expected,0);U16(expected,5);U16(expected,0);
 U32(expected,5);U16(expected,13);U16(expected,0);
 U32(expected,18);U16(expected,18);U16(expected,0);
 U32(expected,68);U32(expected,132);U32(expected,53);U32(expected,185);
 U8(expected,1);U8(expected,1);U16(expected,1);U16(expected,0);U16(expected,2);U16(expected,0);U32(expected,0);U32(expected,36);U16(expected,17);U16(expected,0);
 for(const auto byte:digest)U8(expected,byte);
 for(unsigned i=0;i<10U;++i)U8(expected,0);
 for(const std::string_view text:{"world","medieval-1200","equirectangular-v1","province/data.bin"})for(const unsigned char c:text)U8(expected,c);
 if(!Check(expected.size()==185U,"golden vector has canonical byte length"))return false;
 if(!Check(actual==expected,"STGLYR01 writer matches fixed golden bytes"))return false;
 StgLayerCatalog parsed;
 return Check(StgLayerCatalogReader::Read(expected,support,parsed).ok()&&parsed.layers.size()==1U&&parsed.era_map_revision==7U,"fixed golden bytes parse with expected identity");
}
bool RoundTripAndDeterminism(){auto c=MakeCatalog();std::vector<std::byte> first,second;const auto support=Supports();if(!Check(StgLayerCatalogWriter::Write(c,support,first).ok(),"catalog writer succeeds"))return false;auto reversed=c;std::reverse(reversed.layers.begin(),reversed.layers.end());if(!Check(StgLayerCatalogWriter::Write(reversed,support,second).ok(),"writer accepts unordered layer input"))return false;if(!Check(first==second,"writer output is deterministic across input order"))return false;StgLayerCatalog parsed;if(!Check(StgLayerCatalogReader::Read(first,support,parsed).ok(),"writer output parses"))return false;return Check(parsed.layers.size()==5&&parsed.layers[1].descriptor.kind==MapLayerKind::Topology&&parsed.layers[3].dependencies==4U&&parsed.era_map_revision==7,"round-trip preserves identity, order and dependencies");}
bool SubsetLayers(){auto c=MakeCatalog();c.layers.erase(std::remove_if(c.layers.begin(),c.layers.end(),[](const StgLayerCatalogEntry& e){return e.descriptor.kind!=MapLayerKind::Province&&e.descriptor.kind!=MapLayerKind::Political;}),c.layers.end());std::vector<std::byte> bytes;const auto support=Supports();if(!Check(StgLayerCatalogWriter::Write(c,support,bytes).ok(),"sparse layer set serializes"))return false;StgLayerCatalog parsed;if(!Check(StgLayerCatalogReader::Read(bytes,support,parsed).ok(),"sparse layer set parses"))return false;return Check(parsed.layers.size()==2&&parsed.layers[1].descriptor.kind==MapLayerKind::Political,"sparse kinds compact correctly");}
bool RejectsInvalidAndPreservesOutput(){const auto support=Supports();std::vector<std::byte> output{std::byte{0xAA}};auto c=MakeCatalog();c.layers[0].manifest_path="../escape.bin";if(!Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kInvalidPath,"unsafe path rejected"))return false;if(!Check(output.size()==1&&output[0]==std::byte{0xAA},"failed write preserves destination"))return false;c=MakeCatalog();c.layers[0].descriptor.data_format_major=2;if(!Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kLayerSetRejected,"unsupported per-layer format rejected"))return false;c=MakeCatalog();c.layers[0].content_sha256={};if(!Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kInvalidDigest,"zero digest rejected"))return false;c=MakeCatalog();c.layers[0].manifest_path="province/data.bin";if(!Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kInvalidPath,"duplicate path rejected"))return false;return Check(output.size()==1&&output[0]==std::byte{0xAA},"all failed writes preserve destination");}
bool RejectsDependencyAndMissingProvince(){const auto support=Supports();std::vector<std::byte> output;auto c=MakeCatalog();for(auto& e:c.layers){if(e.descriptor.kind==MapLayerKind::Topology)e.dependencies=8U;if(e.descriptor.kind==MapLayerKind::Terrain)e.dependencies=2U;}if(!Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kInvalidDependencies,"dependency cycle rejected"))return false;c=MakeCatalog();for(auto& e:c.layers)if(e.descriptor.kind==MapLayerKind::Province)e.required=false;return Check(StgLayerCatalogWriter::Write(c,support,output).code==StgLayerCatalogCode::kInvalidLayerRecord,"required Province enforced");}
}  // namespace
int main(){if(!GoldenByteVector()||!RoundTripAndDeterminism()||!SubsetLayers()||!RejectsInvalidAndPreservesOutput()||!RejectsDependencyAndMissingProvince())return EXIT_FAILURE;std::cout<<"STGLYR01 writer tests passed.\n";return EXIT_SUCCESS;}
