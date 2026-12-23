#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace strategos::map {
namespace {
constexpr std::array<std::uint32_t,64> kRoundConstants{
 0x428A2F98U,0x71374491U,0xB5C0FBCFU,0xE9B5DBA5U,0x3956C25BU,0x59F111F1U,0x923F82A4U,0xAB1C5ED5U,
 0xD807AA98U,0x12835B01U,0x243185BEU,0x550C7DC3U,0x72BE5D74U,0x80DEB1FEU,0x9BDC06A7U,0xC19BF174U,
 0xE49B69C1U,0xEFBE4786U,0x0FC19DC6U,0x240CA1CCU,0x2DE92C6FU,0x4A7484AAU,0x5CB0A9DCU,0x76F988DAU,
 0x983E5152U,0xA831C66DU,0xB00327C8U,0xBF597FC7U,0xC6E00BF3U,0xD5A79147U,0x06CA6351U,0x14292967U,
 0x27B70A85U,0x2E1B2138U,0x4D2C6DFCU,0x53380D13U,0x650A7354U,0x766A0ABBU,0x81C2C92EU,0x92722C85U,
 0xA2BFE8A1U,0xA81A664BU,0xC24B8B70U,0xC76C51A3U,0xD192E819U,0xD6990624U,0xF40E3585U,0x106AA070U,
 0x19A4C116U,0x1E376C08U,0x2748774CU,0x34B0BCB5U,0x391C0CB3U,0x4ED8AA4AU,0x5B9CCA4FU,0x682E6FF3U,
 0x748F82EEU,0x78A5636FU,0x84C87814U,0x8CC70208U,0x90BEFFFAU,0xA4506CEBU,0xBEF9A3F7U,0xC67178F2U
};
std::uint32_t ReadBigEndian(const std::byte* p) noexcept {
 return (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(p[0]))<<24U) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(p[1]))<<16U) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(p[2]))<<8U) |
         static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(p[3]));
}
}  // namespace

void Sha256Hasher::Transform(const std::byte* block) noexcept {
 std::array<std::uint32_t,64> w{};
 for(std::size_t i=0;i<16U;++i)w[i]=ReadBigEndian(block+i*4U);
 for(std::size_t i=16U;i<64U;++i){const auto x=w[i-15U],y=w[i-2U];const auto s0=std::rotr(x,7)^std::rotr(x,18)^(x>>3U);const auto s1=std::rotr(y,17)^std::rotr(y,19)^(y>>10U);w[i]=w[i-16U]+s0+w[i-7U]+s1;}
 auto a=state_[0],b=state_[1],c=state_[2],d=state_[3],e=state_[4],f=state_[5],g=state_[6],h=state_[7];
 for(std::size_t i=0;i<64U;++i){const auto s1=std::rotr(e,6)^std::rotr(e,11)^std::rotr(e,25);const auto choice=(e&f)^((~e)&g);const auto t1=h+s1+choice+kRoundConstants[i]+w[i];const auto s0=std::rotr(a,2)^std::rotr(a,13)^std::rotr(a,22);const auto majority=(a&b)^(a&c)^(b&c);const auto t2=s0+majority;h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;}
 state_[0]+=a;state_[1]+=b;state_[2]+=c;state_[3]+=d;state_[4]+=e;state_[5]+=f;state_[6]+=g;state_[7]+=h;
}

bool Sha256Hasher::Update(const std::span<const std::byte> bytes) noexcept {
 constexpr std::uint64_t kMaximumBytes=std::numeric_limits<std::uint64_t>::max()/8U;
 if(finalized_||bytes.size()>kMaximumBytes-total_bytes_)return false;
 total_bytes_+=static_cast<std::uint64_t>(bytes.size());
 std::size_t offset=0;
 while(offset<bytes.size()){const std::size_t count=std::min(buffer_.size()-buffered_bytes_,bytes.size()-offset);std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(offset),count,buffer_.begin()+static_cast<std::ptrdiff_t>(buffered_bytes_));offset+=count;buffered_bytes_+=count;if(buffered_bytes_==buffer_.size()){Transform(buffer_.data());buffered_bytes_=0;}}
 return true;
}

bool Sha256Hasher::Finalize(Sha256Digest& digest) noexcept {
 if(finalized_)return false;
 const std::uint64_t bit_length=total_bytes_*8U;
 buffer_[buffered_bytes_++]=std::byte{0x80};
 if(buffered_bytes_>56U){std::fill(buffer_.begin()+static_cast<std::ptrdiff_t>(buffered_bytes_),buffer_.end(),std::byte{0});Transform(buffer_.data());buffered_bytes_=0;}
 std::fill(buffer_.begin()+static_cast<std::ptrdiff_t>(buffered_bytes_),buffer_.begin()+56,std::byte{0});
 for(std::size_t i=0;i<8U;++i)buffer_[63U-i]=static_cast<std::byte>((bit_length>>(i*8U))&0xFFU);
 Transform(buffer_.data());
 for(std::size_t i=0;i<state_.size();++i){digest[i*4U]=static_cast<std::byte>(state_[i]>>24U);digest[i*4U+1U]=static_cast<std::byte>(state_[i]>>16U);digest[i*4U+2U]=static_cast<std::byte>(state_[i]>>8U);digest[i*4U+3U]=static_cast<std::byte>(state_[i]);}
 finalized_=true;return true;
}

Sha256Digest ComputeSha256(const std::span<const std::byte> bytes) noexcept {
 Sha256Hasher hasher;Sha256Digest digest{};if(!hasher.Update(bytes)||!hasher.Finalize(digest))return {};return digest;
}

bool Sha256DigestsEqual(const Sha256Digest& left,const Sha256Digest& right) noexcept {
 std::uint8_t difference=0;
 for(std::size_t i=0;i<left.size();++i)difference|=static_cast<std::uint8_t>(std::to_integer<std::uint8_t>(left[i])^std::to_integer<std::uint8_t>(right[i]));
 return difference==0U;
}

bool VerifySha256(const std::span<const std::byte> bytes,const Sha256Digest& expected) noexcept {
 return Sha256DigestsEqual(ComputeSha256(bytes),expected);
}

}  // namespace strategos::map
