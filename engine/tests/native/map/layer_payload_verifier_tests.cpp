#include "strategos/map/layer_payload_verifier.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace strategos::map;
class VectorStream final:public LayerPayloadStream{
public:
 VectorStream(std::vector<std::byte> data,std::size_t chunk=13):data_(std::move(data)),chunk_(chunk){}
 LayerPayloadReadStatus Read(std::span<std::byte> destination,std::size_t& bytes_read) noexcept override{
  bytes_read=0;if(error_)return LayerPayloadReadStatus::kError;if(zero_progress_)return LayerPayloadReadStatus::kData;
  if(offset_>=data_.size())return LayerPayloadReadStatus::kEnd;
  const auto count=std::min({destination.size(),chunk_,data_.size()-offset_});std::copy_n(data_.begin()+static_cast<std::ptrdiff_t>(offset_),count,destination.begin());offset_+=count;bytes_read=count;return LayerPayloadReadStatus::kData;
 }
 bool error_=false,zero_progress_=false;
private:std::vector<std::byte> data_;std::size_t chunk_,offset_=0;
};
bool Check(bool v,std::string_view m){if(!v)std::cerr<<"FAILED: "<<m<<'\n';return v;}
std::vector<std::byte> Bytes(std::string_view s){std::vector<std::byte> v;v.reserve(s.size());for(const unsigned char c:s)v.push_back(static_cast<std::byte>(c));return v;}
bool ValidStream(){auto data=Bytes("payload split into deliberately small read chunks");const auto digest=ComputeSha256(data);VectorStream stream(data,3);const auto result=VerifyLayerPayloadDigest(stream,digest,data.size());return Check(result.ok(),"valid stream digest accepted")&&Check(result.bytes_hashed==data.size(),"verified byte count reported");}
bool RejectsMismatchAndLimit(){auto data=Bytes("integrity mismatch");auto wrong=ComputeSha256(data);wrong[4]^=std::byte{0x80};VectorStream mismatch(data,5);if(!Check(VerifyLayerPayloadDigest(mismatch,wrong,100).code==LayerPayloadVerificationCode::kDigestMismatch,"digest mismatch rejected"))return false;VectorStream too_large(data,4);return Check(VerifyLayerPayloadDigest(too_large,ComputeSha256(data),data.size()-1U).code==LayerPayloadVerificationCode::kSizeLimitExceeded,"payload over configured byte limit rejected");}
bool RejectsBadStreams(){auto data=Bytes("stream errors");const auto digest=ComputeSha256(data);VectorStream failed(data);failed.error_=true;if(!Check(VerifyLayerPayloadDigest(failed,digest,100).code==LayerPayloadVerificationCode::kReadError,"stream read error propagated"))return false;VectorStream stalled(data);stalled.zero_progress_=true;return Check(VerifyLayerPayloadDigest(stalled,digest,100).code==LayerPayloadVerificationCode::kInvalidReadResult,"zero-progress data read rejected");}
bool EmptyPayload(){const std::vector<std::byte> empty;VectorStream stream(empty);const auto result=VerifyLayerPayloadDigest(stream,ComputeSha256(empty),0);return Check(result.ok()&&result.bytes_hashed==0,"empty payload can be verified with zero-byte limit");}
}  // namespace
int main(){if(!ValidStream()||!RejectsMismatchAndLimit()||!RejectsBadStreams()||!EmptyPayload())return EXIT_FAILURE;std::cout<<"Layer payload verifier tests passed.\n";return EXIT_SUCCESS;}
