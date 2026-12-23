#include "strategos/map/layer_package_preflight.hpp"

#include <algorithm>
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
class MemoryStream final:public LayerPayloadStream{public:void Set(const std::vector<std::byte>* data,bool fail=false){data_=data;offset_=0;fail_=fail;}LayerPayloadReadStatus Read(std::span<std::byte> out,std::size_t& count) noexcept override{count=0;if(fail_)return LayerPayloadReadStatus::kError;if(data_==nullptr||offset_>=data_->size())return LayerPayloadReadStatus::kEnd;count=std::min<std::size_t>({out.size(),11U,data_->size()-offset_});std::copy_n(data_->begin()+static_cast<std::ptrdiff_t>(offset_),count,out.begin());offset_+=count;return LayerPayloadReadStatus::kData;}private:const std::vector<std::byte>* data_=nullptr;std::size_t offset_=0;bool fail_=false;};
class MemorySource final:public LayerPayloadSource{public:std::vector<std::pair<std::string,std::vector<std::byte>>> files;std::string fail_path;MemoryStream stream;std::size_t opens=0,closes=0;LayerPayloadStream* Open(std::string_view path) noexcept override{++opens;for(const auto& f:files)if(f.first==path){stream.Set(&f.second,path==fail_path);return &stream;}return nullptr;}void Close(LayerPayloadStream&) noexcept override{++closes;}};
bool Check(bool v,std::string_view m){if(!v)std::cerr<<"FAILED: "<<m<<'\n';return v;}
std::vector<std::byte> Bytes(std::string_view s){std::vector<std::byte> v;v.reserve(s.size());for(const unsigned char c:s)v.push_back(static_cast<std::byte>(c));return v;}
StgLayerCatalog Catalog(const std::vector<std::byte>& province,const std::vector<std::byte>& topology){StgLayerCatalog c;c.map_set_id="world";c.era_map_id="era-1";c.coordinate_reference_id="crs-1";c.era_map_revision=1;c.province_count=10;StgLayerCatalogEntry p;p.descriptor.kind=MapLayerKind::Province;p.descriptor.map_set_id=c.map_set_id;p.descriptor.era_map_id=c.era_map_id;p.descriptor.coordinate_reference_id=c.coordinate_reference_id;p.descriptor.era_map_revision=1;p.descriptor.province_count=10;p.descriptor.data_format_major=2;p.required=true;p.manifest_path="province/manifest.bin";p.content_sha256=ComputeSha256(province);StgLayerCatalogEntry t;t.descriptor=p.descriptor;t.descriptor.kind=MapLayerKind::Topology;t.required=false;t.manifest_path="topology/manifest.bin";t.content_sha256=ComputeSha256(topology);c.layers={p,t};return c;}
std::array<LayerPayloadLimit,2> Limits(){return {{{MapLayerKind::Province,1024},{MapLayerKind::Topology,1024}}};}
bool ReadyAndOptionalIsolation(){auto p=Bytes("province bytes"),t=Bytes("topology bytes");auto c=Catalog(p,t);MemorySource s;s.files={{"province/manifest.bin",p}};auto r=PreflightLayerPackage(c,Limits(),s);if(!Check(r.ready(),"required Province allows preflight readiness"))return false;if(!Check(r.layers[0].status==LayerPackageLayerStatus::kVerified,"Province verified"))return false;if(!Check(r.layers[1].status==LayerPackageLayerStatus::kOptionalUnavailable,"missing optional Topology isolated"))return false;return Check(s.opens==2&&s.closes==1,"opened streams closed");}
bool RequiredFailuresAbort(){auto p=Bytes("province bytes"),t=Bytes("topology bytes");auto c=Catalog(p,t);MemorySource missing;missing.files={{"topology/manifest.bin",t}};if(!Check(PreflightLayerPackage(c,Limits(),missing).code==LayerPackagePreflightCode::kRequiredLayerUnavailable,"missing required Province aborts"))return false;MemorySource bad;auto corrupt=p;corrupt[0]^=std::byte{1};bad.files={{"province/manifest.bin",corrupt},{"topology/manifest.bin",t}};auto r=PreflightLayerPackage(c,Limits(),bad);return Check(r.code==LayerPackagePreflightCode::kRequiredLayerVerificationFailed,"corrupt required Province aborts");}
bool OptionalCorruptionAndConfigErrors(){
 auto p=Bytes("province bytes"),t=Bytes("topology bytes");auto c=Catalog(p,t);auto corrupt=t;corrupt[0]^=std::byte{1};
 MemorySource s;s.files={{"province/manifest.bin",p},{"topology/manifest.bin",corrupt}};auto r=PreflightLayerPackage(c,Limits(),s);
 if(!Check(r.ready()&&r.layers[1].status==LayerPackageLayerStatus::kOptionalRejected,"corrupt optional Topology isolated"))return false;
 auto unsafe=c;unsafe.layers[1].manifest_path="../outside.bin";MemorySource unsafe_source;
 if(!Check(PreflightLayerPackage(unsafe,Limits(),unsafe_source).code==LayerPackagePreflightCode::kUnsafePath&&unsafe_source.opens==0,"unsafe path rejected before open"))return false;
 auto duplicate=c;duplicate.layers[1].manifest_path="province/manifest.bin";
 if(!Check(PreflightLayerPackage(duplicate,Limits(),unsafe_source).code==LayerPackagePreflightCode::kInvalidCatalog,"duplicate payload path rejected"))return false;
 MemorySource read_error;read_error.files={{"province/manifest.bin",p},{"topology/manifest.bin",t}};read_error.fail_path="topology/manifest.bin";
 auto failed_optional=PreflightLayerPackage(c,Limits(),read_error);
 if(!Check(failed_optional.ready()&&failed_optional.layers[1].status==LayerPackageLayerStatus::kOptionalRejected&&failed_optional.layers[1].verification_code==LayerPayloadVerificationCode::kReadError,"optional IO failure isolated"))return false;
 std::array<LayerPayloadLimit,1> missing_limit{{{MapLayerKind::Province,100}}};
 return Check(PreflightLayerPackage(c,missing_limit,s).code==LayerPackagePreflightCode::kInvalidLimits,"missing per-layer size limit rejected");
}
}  // namespace
int main(){if(!ReadyAndOptionalIsolation()||!RequiredFailuresAbort()||!OptionalCorruptionAndConfigErrors())return EXIT_FAILURE;std::cout<<"Layer package preflight tests passed.\n";return EXIT_SUCCESS;}
