#include "strategos/map/stgmap02_manifest_reader.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {
using strategos::map::StgMap02Manifest;
using strategos::map::StgMap02ManifestCode;
using strategos::map::StgMap02ManifestReader;

void U8(std::vector<std::byte>& b, std::uint8_t v) { b.push_back(static_cast<std::byte>(v)); }
void U16(std::vector<std::byte>& b, std::uint16_t v) {
    U8(b, static_cast<std::uint8_t>(v)); U8(b, static_cast<std::uint8_t>(v >> 8U));
}
void U32(std::vector<std::byte>& b, std::uint32_t v) {
    for (unsigned s = 0; s < 32U; s += 8U) U8(b, static_cast<std::uint8_t>(v >> s));
}
void U64(std::vector<std::byte>& b, std::uint64_t v) {
    for (unsigned s = 0; s < 64U; s += 8U) U8(b, static_cast<std::uint8_t>(v >> s));
}
void F32(std::vector<std::byte>& b, float v) { U32(b, std::bit_cast<std::uint32_t>(v)); }
void F64(std::vector<std::byte>& b, double v) { U64(b, std::bit_cast<std::uint64_t>(v)); }

std::vector<std::byte> Fixture(std::string_view path = "chunks/l0/0_0.stgc") {
    std::vector<std::byte> b;
    for (const char c : std::string_view("STGMAP02")) U8(b, static_cast<std::uint8_t>(c));
    U16(b, 2); U16(b, 80); U32(b, 0);
    U32(b, 1); U32(b, 1); U32(b, 1); U32(b, 0);
    F64(b, 0); F64(b, 0); F64(b, 1); F64(b, 1);
    U64(b, 80); U32(b, 88); U32(b, 100);
    U32(b, 0); U32(b, 0);                         // Province directory.
    U16(b, 1); U16(b, 100); U16(b, 0); U16(b, 0); U32(b, 0x808080FFU);
    U8(b, 0); U8(b, 0); U16(b, 0); U32(b, 0); U32(b, 0);
    F32(b, 0); F32(b, 0); F32(b, 1); F32(b, 1);
    U32(b, 0); U16(b, static_cast<std::uint16_t>(path.size())); U16(b, 0);
    U32(b, 48); U32(b, 48); U32(b, 0x12345678U);
    for (const char c : path) U8(b, static_cast<std::uint8_t>(c));
    return b;
}


bool Check(bool condition, std::string_view message);

std::vector<std::byte> HexBytes(std::string_view hex) {
    const auto nibble = [](const char c) -> unsigned {
        if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<unsigned>(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return static_cast<unsigned>(c - 'A' + 10);
        return 0U;
    };
    std::vector<std::byte> bytes;
    if ((hex.size() & 1U) != 0U) return bytes;
    bytes.reserve(hex.size() / 2U);
    for (std::size_t i = 0; i < hex.size(); i += 2U) {
        bytes.push_back(static_cast<std::byte>((nibble(hex[i]) << 4U) | nibble(hex[i + 1U])));
    }
    return bytes;
}
bool GoldenVectorAndMutationCorpus() {
    constexpr std::string_view golden = "5354474d4150303202005000000000000100000001000000010000000000000000000000000000000000000000000000000000000000f03f000000000000f03f5000000000000000580000006400000000000000000000000100640000000000ff80808000000000000000000000000000000000000000000000803f0000803f00000000120000003000000030000000785634126368756e6b732f6c302f305f302e73746763";
    const auto original = Fixture();
    if (!Check(original == HexBytes(golden), "STGMAP02 manifest matches fixed golden bytes")) return false;
    for (std::size_t offset = 0; offset < original.size(); ++offset) {
        for (unsigned bit = 0; bit < 8U; ++bit) {
            auto mutated = original;
            mutated[offset] ^= static_cast<std::byte>(1U << bit);
            StgMap02Manifest destination;
            destination.province_count = 77U;
            const auto result = StgMap02ManifestReader::Read(mutated, destination);
            if (!result.ok() && destination.province_count != 77U) {
                return Check(false, "failed manifest mutation preserves destination");
            }
            if (result.ok() && (destination.province_count == 0U ||
                destination.chunks.size() != 1U || destination.chunks[0].path.empty())) {
                return Check(false, "accepted manifest mutation retains structural invariants");
            }
        }
    }
    for (std::size_t length = 0; length < original.size(); ++length) {
        StgMap02Manifest destination;
        destination.province_count = 99U;
        const auto truncated = std::span<const std::byte>(original.data(), length);
        if (StgMap02ManifestReader::Read(truncated, destination).ok() ||
            destination.province_count != 99U) {
            return Check(false, "truncated manifest rejected without changing destination");
        }
    }
    return true;
}

bool Check(bool condition, std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

bool ValidManifest() {
    auto bytes = Fixture();
    StgMap02Manifest manifest;
    const auto result = StgMap02ManifestReader::Read(bytes, manifest);
    return Check(result.ok(), "valid manifest should load") &&
        Check(manifest.province_count == 1, "province count should be retained") &&
        Check(manifest.terrains.size() == 1, "terrain table should be parsed") &&
        Check(manifest.chunks.size() == 1, "chunk directory should be parsed") &&
        Check(manifest.chunks[0].path == "chunks/l0/0_0.stgc", "chunk path should be parsed");
}

bool ValidVersion3ManifestCarriesChunkDigest() {
    auto bytes = Fixture();
    bytes[8] = std::byte{3};
    bytes[9] = std::byte{0};
    bytes.insert(bytes.begin() + 148, 32U, std::byte{0xA5});
    StgMap02Manifest manifest;
    const auto result = StgMap02ManifestReader::Read(bytes, manifest);
    return Check(result.ok(), "version 3 manifest loads") &&
           Check(manifest.chunks.size() == 1U, "version 3 chunk directory parsed") &&
           Check(manifest.chunks[0].has_sha256, "version 3 chunk digest is marked present") &&
           Check(manifest.chunks[0].sha256[0] == std::byte{0xA5} &&
                 manifest.chunks[0].sha256[31] == std::byte{0xA5},
                 "version 3 digest bytes retained");
}

bool RejectsTruncationAndTraversal() {
    auto bytes = Fixture();
    StgMap02Manifest manifest;
    const auto truncated = std::span<const std::byte>(bytes).first(bytes.size() - 1U);
    if (!Check(StgMap02ManifestReader::Read(truncated, manifest).code ==
               StgMap02ManifestCode::kInvalidPath, "truncated path should be rejected")) return false;
    auto unsafe = Fixture("chunks/../outside.stgc");
    return Check(StgMap02ManifestReader::Read(unsafe, manifest).code ==
                 StgMap02ManifestCode::kInvalidPath, "path traversal should be rejected");
}

bool FailedReadPreservesDestination() {
    StgMap02Manifest manifest;
    manifest.province_count = 99;
    const std::vector<std::byte> bad{std::byte{0}};
    const auto result = StgMap02ManifestReader::Read(bad, manifest);
    return Check(!result.ok(), "invalid manifest should fail") &&
           Check(manifest.province_count == 99, "failed read must preserve destination");
}
}  // namespace

int main() {
    if (!ValidManifest() || !ValidVersion3ManifestCarriesChunkDigest() ||
        !RejectsTruncationAndTraversal() ||
        !FailedReadPreservesDestination() || !GoldenVectorAndMutationCorpus()) return EXIT_FAILURE;
    std::cout << "STGMAP02 manifest reader tests passed.\n";
    return EXIT_SUCCESS;
}
