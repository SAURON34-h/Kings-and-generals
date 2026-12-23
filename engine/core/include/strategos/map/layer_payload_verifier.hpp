#pragma once

#include "strategos/map/sha256.hpp"
#include <cstddef>
#include <cstdint>
#include <span>

namespace strategos::map {
inline constexpr std::size_t kLayerPayloadVerificationBufferBytes=8192;
enum class LayerPayloadReadStatus : std::uint8_t { kData=0, kEnd, kError };
/** A forward-only payload stream. kData requires 1..destination.size() bytes; kEnd requires zero bytes. */
class LayerPayloadStream {
public:
 virtual ~LayerPayloadStream()=default;
 [[nodiscard]] virtual LayerPayloadReadStatus Read(std::span<std::byte> destination,std::size_t& bytes_read) noexcept=0;
};
enum class LayerPayloadVerificationCode : std::uint8_t { kVerified=0, kReadError, kInvalidReadResult, kSizeLimitExceeded, kHashFailure, kDigestMismatch };
struct LayerPayloadVerificationResult final {
 LayerPayloadVerificationCode code=LayerPayloadVerificationCode::kVerified;
 std::uint64_t bytes_hashed=0;
 [[nodiscard]] constexpr bool ok() const noexcept{return code==LayerPayloadVerificationCode::kVerified;}
};
/** Hashes a forward-only stream using fixed memory and rejects payloads exceeding maximum_bytes. */
[[nodiscard]] LayerPayloadVerificationResult VerifyLayerPayloadDigest(LayerPayloadStream& stream,const Sha256Digest& expected,std::uint64_t maximum_bytes) noexcept;
}  // namespace strategos::map
