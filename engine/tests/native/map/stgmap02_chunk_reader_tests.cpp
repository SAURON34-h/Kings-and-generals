#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/sha256.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using strategos::map::StgMap02ChunkCode;
using strategos::map::StgMap02ChunkData;
using strategos::map::StgMap02ChunkReader;
using strategos::map::StgMap02Manifest;
using strategos::map::StgMap02Terrain;

void U8(std::vector<std::byte>& b, std::uint8_t v) {
    b.push_back(static_cast<std::byte>(v));
}
void U16(std::vector<std::byte>& b, std::uint16_t v) {
    U8(b, static_cast<std::uint8_t>(v));
    U8(b, static_cast<std::uint8_t>(v >> 8U));
}
void U32(std::vector<std::byte>& b, std::uint32_t v) {
    for (unsigned shift = 0; shift < 32U; shift += 8U)
        U8(b, static_cast<std::uint8_t>(v >> shift));
}
void I32(std::vector<std::byte>& b, std::int32_t v) {
    U32(b, std::bit_cast<std::uint32_t>(v));
}
void F32(std::vector<std::byte>& b, float v) {
    U32(b, std::bit_cast<std::uint32_t>(v));
}
std::uint32_t Crc32(const std::vector<std::byte>& b) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const auto raw : b) {
        crc ^= std::to_integer<std::uint8_t>(raw);
        for (unsigned bit = 0; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc ^ 0xFFFFFFFFU;
}

std::vector<std::byte> HoleFixture() {
    std::vector<std::byte> b;
    for(const char c:std::string_view("STGCHK02"))U8(b,static_cast<std::uint8_t>(c));
    U16(b,2);U8(b,0);U8(b,0);I32(b,0);I32(b,0);
    F32(b,0);F32(b,0);F32(b,1);F32(b,1);
    U32(b,1);U32(b,2);U32(b,8);
    U32(b,0);U16(b,1);U16(b,0);U32(b,0);U16(b,2);U16(b,0);U32(b,0);
    U32(b,0);U32(b,4);U32(b,0);
    U32(b,4);U32(b,4);U32(b,1);
    const float xy[]={0,0,1,0,1,1,0,1,.2F,.2F,.2F,.4F,.4F,.4F,.4F,.2F};
    for(float v:xy)F32(b,v);
    return b;
}

std::vector<std::byte> Fixture() {
    std::vector<std::byte> b;
    for (const char c : std::string_view("STGCHK02")) U8(b, static_cast<std::uint8_t>(c));
    U16(b, 2); U8(b, 0); U8(b, 0);
    I32(b, 0); I32(b, 0);
    F32(b, 0); F32(b, 0); F32(b, 1); F32(b, 1);
    U32(b, 1); U32(b, 1); U32(b, 4);
    // One province fragment, one ring, four vertices.
    U32(b, 0); U16(b, 1); U16(b, 0); U32(b, 0);
    U16(b, 1); U16(b, 0); U32(b, 0);
    U32(b, 0); U32(b, 4); U32(b, 0);
    F32(b, 0); F32(b, 0);
    F32(b, 1); F32(b, 0);
    F32(b, 1); F32(b, 1);
    F32(b, 0); F32(b, 1);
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
bool GoldenVector() {
    constexpr std::string_view golden = "53544743484b303202000000000000000000000000000000000000000000803f0000803f010000000100000004000000000000000100000000000000010000000000000000000000040000000000000000000000000000000000803f000000000000803f0000803f000000000000803f";
    return Check(Fixture() == HexBytes(golden), "STGCHK02 chunk matches fixed 112-byte golden vector");
}

StgMap02Manifest ManifestFor(const std::vector<std::byte>& bytes) {
    StgMap02Manifest manifest;
    manifest.province_count = 1;
    manifest.world_min_x = 0;
    manifest.world_min_y = 0;
    manifest.world_max_x = 1;
    manifest.world_max_y = 1;
    manifest.terrains.push_back(StgMap02Terrain{1, 100, 0, 0, 0x808080FFU});
    manifest.chunks.push_back({0, 0, 0, 0, 0, 1, 1,
                               "chunks/l0/0_0.stgc",
                               static_cast<std::uint32_t>(bytes.size()),
                               static_cast<std::uint32_t>(bytes.size()), Crc32(bytes)});
    return manifest;
}

bool Check(bool condition, std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

bool ValidChunk() {
    const auto bytes = Fixture();
    const auto manifest = ManifestFor(bytes);
    StgMap02ChunkData chunk;
    const auto result = StgMap02ChunkReader::Read(bytes, manifest, 0, chunk);
    return Check(result.ok(), "valid chunk loads") &&
           Check(chunk.fragments.size() == 1, "fragment parsed") &&
           Check(chunk.rings.size() == 1, "ring parsed") &&
           Check(chunk.rings[0].flags == 0, "outer ring flag parsed") &&
           Check(chunk.vertices.size() == 4, "vertices parsed") &&
           Check(chunk.vertices[2].x == 1.0F && chunk.vertices[2].y == 1.0F,
                 "vertex coordinates retained");
}

bool RejectsHoleAsFirstRing() {
    auto bytes=Fixture();bytes[76]=std::byte{1};
    auto manifest=ManifestFor(bytes);manifest.chunks[0].crc32=Crc32(bytes);
    StgMap02ChunkData chunk;
    return Check(StgMap02ChunkReader::Read(bytes,manifest,0,chunk).code==
        StgMap02ChunkCode::kInvalidRing,"fragment must begin with an outer ring");
}

bool HoleRingRoundTrip() {
    const auto bytes=HoleFixture();const auto manifest=ManifestFor(bytes);
    StgMap02ChunkData chunk;const auto result=StgMap02ChunkReader::Read(bytes,manifest,0,chunk);
    return Check(result.ok(),"outer plus hole rings load")&&
        Check(chunk.rings.size()==2,"both rings retained")&&
        Check(chunk.rings[0].flags==0&&chunk.rings[1].flags==1,"hole flag retained");
}

bool RejectsSha256MismatchEvenWhenCrcIsRecomputed() {
    auto bytes = Fixture();
    auto manifest = ManifestFor(bytes);
    manifest.chunks[0].sha256 = strategos::map::ComputeSha256(bytes);
    manifest.chunks[0].has_sha256 = true;
    StgMap02ChunkData valid_chunk;
    if (!Check(StgMap02ChunkReader::Read(bytes, manifest, 0, valid_chunk).ok(),
               "valid SHA-256 digest is accepted")) return false;
    bytes.back() ^= std::byte{1};
    manifest.chunks[0].crc32 = Crc32(bytes);
    StgMap02ChunkData chunk;
    return Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
                 StgMap02ChunkCode::kSha256Mismatch,
                 "SHA-256 rejects tampering even when CRC is recomputed");
}

bool RejectsChecksumAndManifestMismatch() {
    auto bytes = Fixture();
    auto manifest = ManifestFor(bytes);
    bytes.back() ^= std::byte{1};
    StgMap02ChunkData chunk;
    if (!Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
               StgMap02ChunkCode::kCrcMismatch, "CRC mismatch rejected")) return false;
    bytes = Fixture();
    manifest = ManifestFor(bytes);
    manifest.chunks[0].grid_x = 4;
    return Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
                 StgMap02ChunkCode::kInvalidHeader, "manifest identity mismatch rejected");
}

bool RejectsMalformedRecords() {
    auto bytes = Fixture();
    auto manifest = ManifestFor(bytes);
    StgMap02ChunkData chunk;
    // Terrain ID in the fragment record.
    bytes[50] = std::byte{9};
    manifest.chunks[0].crc32 = Crc32(bytes);
    if (!Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
               StgMap02ChunkCode::kInvalidFragment, "unknown terrain rejected")) return false;

    bytes = Fixture();
    manifest = ManifestFor(bytes);
    // First vertex x is outside the chunk bounds.
    bytes[80] = std::byte{0};
    bytes[81] = std::byte{0};
    bytes[82] = std::byte{0};
    bytes[83] = std::byte{0x40};
    manifest.chunks[0].crc32 = Crc32(bytes);
    return Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
                 StgMap02ChunkCode::kInvalidVertex, "out-of-bounds vertex rejected");
}

bool RejectsDegenerateRings() {
    auto bytes = Fixture();
    auto manifest = ManifestFor(bytes);
    StgMap02ChunkData chunk;
    // Collapse all four vertices onto the y=0 line.
    for (const std::size_t offset : {84U, 92U, 100U, 108U}) {
        bytes[offset] = std::byte{0};
        bytes[offset + 1U] = std::byte{0};
        bytes[offset + 2U] = std::byte{0};
        bytes[offset + 3U] = std::byte{0};
    }
    manifest.chunks[0].crc32 = Crc32(bytes);
    if (!Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
               StgMap02ChunkCode::kInvalidRing, "zero-area ring rejected")) return false;

    bytes = Fixture();
    manifest = ManifestFor(bytes);
    // Make vertex 1 identical to vertex 0, producing a zero-length edge.
    for (std::size_t i = 0; i < 8U; ++i) bytes[88U + i] = bytes[80U + i];
    manifest.chunks[0].crc32 = Crc32(bytes);
    return Check(StgMap02ChunkReader::Read(bytes, manifest, 0, chunk).code ==
                 StgMap02ChunkCode::kInvalidRing, "zero-length ring edge rejected");
}

bool FailedReadPreservesDestination() {
    const auto bytes = Fixture();
    const auto manifest = ManifestFor(bytes);
    StgMap02ChunkData chunk;
    chunk.grid_x = 42;
    const std::vector<std::byte> invalid{std::byte{0}};
    const auto result = StgMap02ChunkReader::Read(invalid, manifest, 0, chunk);
    return Check(!result.ok(), "invalid input rejected") &&
           Check(chunk.grid_x == 42, "failed read preserves destination");
}

bool DeterministicMutationCorpus() {
    const auto original = Fixture();
    for (std::size_t offset = 0; offset < original.size(); ++offset) {
        for (unsigned bit = 0; bit < 8U; ++bit) {
            auto mutated = original;
            mutated[offset] ^= static_cast<std::byte>(1U << bit);
            const auto manifest = ManifestFor(mutated);
            StgMap02ChunkData destination;
            destination.grid_x = 4242;
            const auto result = StgMap02ChunkReader::Read(
                mutated, manifest, 0, destination);
            if (!result.ok() && destination.grid_x != 4242) {
                std::cerr << "FAILED: failed mutation read changed destination at byte "
                          << offset << '\n';
                return false;
            }
        }
    }
    const auto manifest = ManifestFor(original);
    for (std::size_t length = 0; length < original.size(); ++length) {
        StgMap02ChunkData destination;
        destination.grid_x = 31337;
        const auto prefix = std::span<const std::byte>(original.data(), length);
        const auto result = StgMap02ChunkReader::Read(prefix, manifest, 0, destination);
        if (result.ok() || destination.grid_x != 31337) {
            std::cerr << "FAILED: truncated mutation changed destination at length "
                      << length << '\n';
            return false;
        }
    }
    return true;
}

}  // namespace

int main() {
    if (!ValidChunk() || !GoldenVector() || !HoleRingRoundTrip() || !RejectsHoleAsFirstRing() || !RejectsChecksumAndManifestMismatch() ||
        !RejectsMalformedRecords() || !RejectsDegenerateRings() ||
        !RejectsSha256MismatchEvenWhenCrcIsRecomputed() || !FailedReadPreservesDestination() ||
        !DeterministicMutationCorpus())
        return EXIT_FAILURE;
    std::cout << "STGCHK02 chunk reader tests passed.\n";
    return EXIT_SUCCESS;
}
