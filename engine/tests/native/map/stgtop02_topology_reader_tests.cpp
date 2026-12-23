#include "strategos/map/stgtop02_topology_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {
using strategos::map::StgTop02Code;
using strategos::map::StgTop02Topology;
using strategos::map::StgTop02TopologyReader;

void U8(std::vector<std::byte>& b, std::uint8_t v) { b.push_back(static_cast<std::byte>(v)); }
void U16(std::vector<std::byte>& b, std::uint16_t v) {
    U8(b, static_cast<std::uint8_t>(v)); U8(b, static_cast<std::uint8_t>(v >> 8U));
}
void U32(std::vector<std::byte>& b, std::uint32_t v) {
    for (unsigned s = 0; s < 32U; s += 8U) U8(b, static_cast<std::uint8_t>(v >> s));
}
std::uint32_t Crc32(const std::vector<std::byte>& b, std::size_t start) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = start; i < b.size(); ++i) {
        crc ^= std::to_integer<std::uint8_t>(b[i]);
        for (unsigned bit = 0; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc ^ 0xFFFFFFFFU;
}
std::vector<std::byte> Fixture() {
    std::vector<std::byte> b;
    for (const char c : "STGTOP02") if (c != '\0') U8(b, static_cast<std::uint8_t>(c));
    U16(b, 2); U16(b, 32); U32(b, 2); U32(b, 2); U32(b, 12); U32(b, 0); U32(b, 0);
    U32(b, 0); U32(b, 1); U8(b, 0); U8(b, 0); U16(b, 100);
    U32(b, 1); U32(b, 0); U8(b, 0); U8(b, 0); U16(b, 100);
    const auto crc = Crc32(b, 32);
    b[28] = static_cast<std::byte>(crc);
    b[29] = static_cast<std::byte>(crc >> 8U);
    b[30] = static_cast<std::byte>(crc >> 16U);
    b[31] = static_cast<std::byte>(crc >> 24U);
    return b;
}

bool Check(bool ok, const char* message);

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
    constexpr std::string_view golden = "535447544f5030320200200002000000020000000c000000000000009813e3c9000000000100000000006400010000000000000000006400";
    const auto original = Fixture();
    if (!Check(original == HexBytes(golden), "STGTOP02 topology matches fixed golden bytes")) return false;
    for (std::size_t offset = 0; offset < original.size(); ++offset) {
        for (unsigned bit = 0; bit < 8U; ++bit) {
            auto mutated = original;
            mutated[offset] ^= static_cast<std::byte>(1U << bit);
            StgTop02Topology destination;
            destination.province_count = 77U;
            const auto result = StgTop02TopologyReader::Read(mutated, 2U, destination);
            if (!result.ok() && destination.province_count != 77U) {
                return Check(false, "failed topology mutation preserves destination");
            }
            if (result.ok() && (destination.province_count != 2U || destination.edges.size() != 2U)) {
                return Check(false, "accepted topology mutation retains structural invariants");
            }
        }
    }
    for (std::size_t length = 0; length < original.size(); ++length) {
        StgTop02Topology destination;
        destination.province_count = 99U;
        const auto truncated = std::span<const std::byte>(original.data(), length);
        if (StgTop02TopologyReader::Read(truncated, 2U, destination).ok() ||
            destination.province_count != 99U) {
            return Check(false, "truncated topology rejected without changing destination");
        }
    }
    return true;
}

bool Check(bool ok, const char* message) {
    if (!ok) std::cerr << "FAILED: " << message << '\n';
    return ok;
}
bool Valid() {
    const auto bytes = Fixture();
    StgTop02Topology topology;
    const auto result = StgTop02TopologyReader::Read(bytes, 2, topology);
    return Check(result.ok(), "valid topology loads") &&
           Check(topology.province_count == 2, "province count retained") &&
           Check(topology.edges.size() == 2, "directed edges parsed");
}
bool RejectsCorruptionAndBadReference() {
    auto corrupt = Fixture();
    corrupt.back() ^= std::byte{1};
    StgTop02Topology topology;
    if (!Check(StgTop02TopologyReader::Read(corrupt, 2, topology).code ==
               StgTop02Code::kCrcMismatch, "CRC mismatch rejected")) return false;
    auto invalid = Fixture();
    // First edge's destination is at byte 36.
    invalid[36] = std::byte{2};
    const auto crc = Crc32(invalid, 32);
    invalid[28] = static_cast<std::byte>(crc);
    invalid[29] = static_cast<std::byte>(crc >> 8U);
    invalid[30] = static_cast<std::byte>(crc >> 16U);
    invalid[31] = static_cast<std::byte>(crc >> 24U);
    return Check(StgTop02TopologyReader::Read(invalid, 2, topology).code ==
                 StgTop02Code::kInvalidEdge, "out-of-range province rejected");
}
bool PreservesDestinationOnFailure() {
    StgTop02Topology topology;
    topology.province_count = 77;
    const std::vector<std::byte> bad{std::byte{0}};
    const auto result = StgTop02TopologyReader::Read(bad, 2, topology);
    return Check(!result.ok(), "invalid input fails") &&
           Check(topology.province_count == 77, "failed read preserves destination");
}
}  // namespace

int main() {
    if (!Valid() || !RejectsCorruptionAndBadReference() || !PreservesDestinationOnFailure() ||
        !GoldenVectorAndMutationCorpus())
        return EXIT_FAILURE;
    std::cout << "STGTOP02 topology reader tests passed.\n";
    return EXIT_SUCCESS;
}
