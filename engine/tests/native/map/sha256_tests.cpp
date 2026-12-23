#include "strategos/map/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace strategos::map;
std::uint8_t HexDigit(char c){if(c>='0'&&c<='9')return static_cast<std::uint8_t>(c-'0');if(c>='a'&&c<='f')return static_cast<std::uint8_t>(c-'a'+10);return 0xFFU;}
Sha256Digest Digest(std::string_view hex){Sha256Digest out{};if(hex.size()!=64U)return out;for(std::size_t i=0;i<32U;++i){const auto hi=HexDigit(hex[i*2U]),lo=HexDigit(hex[i*2U+1U]);out[i]=static_cast<std::byte>((hi<<4U)|lo);}return out;}
bool Check(bool value,std::string_view message){if(!value)std::cerr<<"FAILED: "<<message<<'\n';return value;}
std::vector<std::byte> Bytes(std::string_view text){std::vector<std::byte> out;out.reserve(text.size());for(const unsigned char c:text)out.push_back(static_cast<std::byte>(c));return out;}
bool KnownVectors(){
 const auto empty=Bytes("");if(!Check(ComputeSha256(empty)==Digest("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),"empty SHA-256 vector"))return false;
 const auto abc=Bytes("abc");if(!Check(ComputeSha256(abc)==Digest("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),"abc SHA-256 vector"))return false;
 const auto long_text=Bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");if(!Check(ComputeSha256(long_text)==Digest("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),"multi-block SHA-256 vector"))return false;
 std::vector<std::byte> million_a(1000000U,static_cast<std::byte>('a'));return Check(ComputeSha256(million_a)==Digest("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"),"million-a SHA-256 vector");
}
bool IncrementalAndVerification(){
 const auto bytes=Bytes("streaming payload verification across multiple updates");Sha256Hasher hasher;
 for(std::size_t i=0;i<bytes.size();){const auto count=std::min<std::size_t>(7U,bytes.size()-i);if(!Check(hasher.Update(std::span<const std::byte>(bytes).subspan(i,count)),"incremental update accepted"))return false;i+=count;}
 Sha256Digest digest{};if(!Check(hasher.Finalize(digest),"finalize succeeds"))return false;
 if(!Check(digest==ComputeSha256(bytes),"incremental digest matches one-shot digest"))return false;
 if(!Check(VerifySha256(bytes,digest),"matching payload digest verifies"))return false;
 auto wrong=digest;wrong[0]^=std::byte{1};if(!Check(!VerifySha256(bytes,wrong),"mismatched payload digest rejected"))return false;
 return Check(!hasher.Update(bytes),"updates after finalize rejected");
}
}  // namespace
int main(){if(!KnownVectors()||!IncrementalAndVerification())return EXIT_FAILURE;std::cout<<"SHA-256 tests passed.\n";return EXIT_SUCCESS;}
