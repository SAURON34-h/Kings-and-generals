#include "strategos/map/stgtop02_topology_reader.hpp"

#include <array>
#include <bit>
#include <limits>
#include <tuple>
#include <utility>

namespace strategos::map {
namespace {
constexpr std::size_t kHeaderBytes = 32;
constexpr std::size_t kEdgeBytes = 12;
constexpr std::uint32_t kMaxProvinces = 4'000'000U;
constexpr std::uint32_t kMaxEdges = 48'000'000U;

class Reader final {
public:
    explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}
    bool U8(std::uint8_t& out) noexcept {
        if (position_ >= bytes_.size()) return false;
        out = std::to_integer<std::uint8_t>(bytes_[position_++]);
        return true;
    }
    bool U16(std::uint16_t& out) noexcept {
        std::uint8_t a = 0, b = 0;
        if (!U8(a) || !U8(b)) return false;
        out = static_cast<std::uint16_t>(a | (static_cast<std::uint16_t>(b) << 8U));
        return true;
    }
    bool U32(std::uint32_t& out) noexcept {
        std::uint32_t value = 0;
        for (unsigned shift = 0; shift < 32U; shift += 8U) {
            std::uint8_t byte = 0;
            if (!U8(byte)) return false;
            value |= static_cast<std::uint32_t>(byte) << shift;
        }
        out = value;
        return true;
    }
    bool Magic(const std::array<char, 8>& expected) noexcept {
        for (const char c : expected) {
            std::uint8_t value = 0;
            if (!U8(value) || value != static_cast<std::uint8_t>(c)) return false;
        }
        return true;
    }
private:
    std::span<const std::byte> bytes_;
    std::size_t position_ = 0;
};

std::uint32_t Crc32(std::span<const std::byte> bytes) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::byte raw : bytes) {
        crc ^= std::to_integer<std::uint8_t>(raw);
        for (unsigned bit = 0; bit < 8U; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}
}  // namespace

StgTop02Result StgTop02TopologyReader::Read(
    const std::span<const std::byte> bytes,
    const std::uint32_t expected_province_count,
    StgTop02Topology& destination) {
    Reader reader(bytes);
    if (!reader.Magic({'S','T','G','T','O','P','0','2'}))
        return {StgTop02Code::kInvalidMagic, 0};

    std::uint16_t version = 0, header_bytes = 0;
    std::uint32_t province_count = 0, edge_count = 0, edge_bytes = 0;
    std::uint32_t flags = 0, expected_crc = 0;
    if (!reader.U16(version) || !reader.U16(header_bytes) ||
        !reader.U32(province_count) || !reader.U32(edge_count) ||
        !reader.U32(edge_bytes) || !reader.U32(flags) || !reader.U32(expected_crc))
        return {StgTop02Code::kTruncatedData, 0};

    if (version != 2U) return {StgTop02Code::kUnsupportedVersion, 0};
    if (header_bytes != kHeaderBytes || flags != 0U ||
        province_count == 0U || province_count > kMaxProvinces ||
        province_count != expected_province_count || edge_bytes != kEdgeBytes ||
        edge_count > kMaxEdges)
        return {StgTop02Code::kInvalidHeader, 0};

    if (edge_count > (std::numeric_limits<std::size_t>::max() - kHeaderBytes) / kEdgeBytes)
        return {StgTop02Code::kInvalidLength, 0};
    const std::size_t payload_bytes = static_cast<std::size_t>(edge_count) * kEdgeBytes;
    if (bytes.size() != kHeaderBytes + payload_bytes)
        return {StgTop02Code::kInvalidLength, 0};
    const auto payload = bytes.subspan(kHeaderBytes, payload_bytes);
    if (Crc32(payload) != expected_crc) return {StgTop02Code::kCrcMismatch, 0};

    StgTop02Topology parsed;
    parsed.province_count = province_count;
    parsed.edges.reserve(edge_count);
    Reader edges(payload);
    std::tuple<std::uint32_t, std::uint32_t, std::uint8_t> previous{};
    for (std::uint32_t i = 0; i < edge_count; ++i) {
        StgTop02Edge edge;
        if (!edges.U32(edge.from) || !edges.U32(edge.to) ||
            !edges.U8(edge.type) || !edges.U8(edge.flags) ||
            !edges.U16(edge.cost_modifier))
            return {StgTop02Code::kTruncatedData, i};
        const auto key = std::tuple{edge.from, edge.to, edge.type};
        if (edge.from >= province_count || edge.to >= province_count ||
            edge.from == edge.to || edge.type > 5U || edge.flags != 0U ||
            (i != 0U && key <= previous))
            return {StgTop02Code::kInvalidEdge, i};
        previous = key;
        parsed.edges.push_back(edge);
    }

    destination = std::move(parsed);
    return {};
}
}  // namespace strategos::map
