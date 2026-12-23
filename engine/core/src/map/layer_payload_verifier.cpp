#include "strategos/map/layer_payload_verifier.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace strategos::map {
LayerPayloadVerificationResult VerifyLayerPayloadDigest(LayerPayloadStream& stream,const Sha256Digest& expected,const std::uint64_t maximum_bytes) noexcept {
 Sha256Hasher hasher;std::array<std::byte,kLayerPayloadVerificationBufferBytes> buffer{};std::uint64_t total=0;
 for(;;){
  const std::uint64_t remaining=maximum_bytes-total;
  const std::size_t request=remaining==0U?1U:static_cast<std::size_t>(std::min<std::uint64_t>(remaining,buffer.size()));
  std::size_t bytes_read=0;const auto status=stream.Read(std::span<std::byte>(buffer).first(request),bytes_read);
  if(status==LayerPayloadReadStatus::kError)return {LayerPayloadVerificationCode::kReadError,total};
  if(status==LayerPayloadReadStatus::kEnd){if(bytes_read!=0U)return {LayerPayloadVerificationCode::kInvalidReadResult,total};break;}
  if(status!=LayerPayloadReadStatus::kData||bytes_read==0U||bytes_read>request)return {LayerPayloadVerificationCode::kInvalidReadResult,total};
  if(remaining==0U||bytes_read>remaining)return {LayerPayloadVerificationCode::kSizeLimitExceeded,total};
  const auto chunk=std::span<const std::byte>(buffer).first(bytes_read);
  if(!hasher.Update(chunk))return {LayerPayloadVerificationCode::kHashFailure,total};
  total+=bytes_read;
 }
 Sha256Digest actual{};if(!hasher.Finalize(actual))return {LayerPayloadVerificationCode::kHashFailure,total};
 if(!Sha256DigestsEqual(actual,expected))return {LayerPayloadVerificationCode::kDigestMismatch,total};
 return {LayerPayloadVerificationCode::kVerified,total};
}
}  // namespace strategos::map
