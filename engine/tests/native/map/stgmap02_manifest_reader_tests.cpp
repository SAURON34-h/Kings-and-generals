#include "strategos/map/stgmap02_manifest_reader.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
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


bool RejectsMalformedPathTable() {
    StgMap02Manifest manifest;
    auto trailing = Fixture();
    trailing.push_back(std::byte{0});
    if (!Check(StgMap02ManifestReader::Read(trailing, manifest).code ==
               StgMap02ManifestCode::kInvalidSectionLayout,
               "trailing manifest bytes should be rejected")) return false;

    std::string invalid_utf8 = "chunks/";
    invalid_utf8.push_back(static_cast<char>(0xC0));
    invalid_utf8.push_back(static_cast<char>(0xAF));
    invalid_utf8 += ".stgc";
    auto invalid = Fixture(invalid_utf8);
    if (!Check(StgMap02ManifestReader::Read(invalid, manifest).code ==
               StgMap02ManifestCode::kInvalidPath,
               "invalid UTF-8 path should be rejected")) return false;

    auto bad_offset = Fixture();
    // The path offset field is at byte 128 in the one-chunk fixture.
    bad_offset[128] = std::byte{1};
    return Check(StgMap02ManifestReader::Read(bad_offset, manifest).code ==
                 StgMap02ManifestCode::kInvalidPath,
                 "non-canonical path-table offset should be rejected");
}
\nbool FailedReadPreservesDestination() {
    StgMap02Manifest manifest;
    manifest.province_count = 99;
    const std::vector<std::byte> bad{std::byte{0}};
    const auto result = StgMap02ManifestReader::Read(bad, manifest);
    return Check(!result.ok(), "invalid manifest should fail") &&
           Check(manifest.province_count == 99, "failed read must preserve destination");
}
}  // namespace

int main() {
    if (!ValidManifest() || !RejectsTruncationAndTraversal() ||
        !FailedReadPreservesDestination()) return EXIT_FAILURE;
    std::cout << "STGMAP02 manifest reader tests passed.\n";
    return EXIT_SUCCESS;
}
