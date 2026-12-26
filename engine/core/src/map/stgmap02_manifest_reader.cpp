#include "strategos/map/stgmap02_manifest_reader.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#include <string_view>
#include <utility>
#include <tuple>

namespace strategos::map {
namespace {

constexpr std::size_t kHeaderBytes = 80;
constexpr std::size_t kProvinceRecordBytes = 8;
constexpr std::size_t kTerrainRecordBytes = 12;
constexpr std::size_t kLegacyChunkRecordBytes = 48;
constexpr std::size_t kSha256ChunkRecordBytes = 80;
constexpr std::uint32_t kMaxProvinces = 4'000'000U;
constexpr std::uint32_t kMaxTerrains = 65'536U;
constexpr std::uint32_t kMaxChunks = 1'000'000U;
constexpr std::uint16_t kLegacyVersion = 2;
constexpr std::uint16_t kSha256Version = 3;

class Reader final {
public:
    explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}

    bool U8(std::uint8_t& out) noexcept { return Unsigned(out, 1); }
    bool U16(std::uint16_t& out) noexcept { return Unsigned(out, 2); }
    bool U32(std::uint32_t& out) noexcept { return Unsigned(out, 4); }
    bool U64(std::uint64_t& out) noexcept { return Unsigned(out, 8); }

    bool I32(std::int32_t& out) noexcept {
        std::uint32_t raw = 0;
        if (!U32(raw)) return false;
        out = std::bit_cast<std::int32_t>(raw);
        return true;
    }
    bool I16(std::int16_t& out) noexcept {
        std::uint16_t raw = 0;
        if (!U16(raw)) return false;
        out = std::bit_cast<std::int16_t>(raw);
        return true;
    }
    bool F32(float& out) noexcept {
        std::uint32_t raw = 0;
        if (!U32(raw)) return false;
        out = std::bit_cast<float>(raw);
        return true;
    }
    bool F64(double& out) noexcept {
        std::uint64_t raw = 0;
        if (!U64(raw)) return false;
        out = std::bit_cast<double>(raw);
        return true;
    }
    bool Magic(const char* expected, std::size_t count) noexcept {
        if (offset_ > bytes_.size() || bytes_.size() - offset_ < count) return false;
        const bool equal = std::memcmp(bytes_.data() + offset_, expected, count) == 0;
        if (equal) offset_ += count;
        return equal;
    }
    bool Seek(std::size_t position) noexcept {
        if (position > bytes_.size()) return false;
        offset_ = position;
        return true;
    }
    [[nodiscard]] std::size_t position() const noexcept { return offset_; }

private:
    template <typename T>
    bool Unsigned(T& out, std::size_t count) noexcept {
        if (offset_ > bytes_.size() || bytes_.size() - offset_ < count) return false;
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < count; ++i) {
            value |= static_cast<std::uint64_t>(
                std::to_integer<std::uint8_t>(bytes_[offset_ + i])) << (8U * i);
        }
        offset_ += count;
        out = static_cast<T>(value);
        return true;
    }

    std::span<const std::byte> bytes_;
    std::size_t offset_ = 0;
};

bool AddMul(std::size_t start, std::uint32_t count, std::size_t width,
            std::size_t& result) noexcept {
    if (count != 0U && width > (std::numeric_limits<std::size_t>::max() - start) / count) {
        return false;
    }
    result = start + static_cast<std::size_t>(count) * width;
    return true;
}

bool SafeRelativePath(const std::string& path) {
    if (path.empty() || path.front() == '/' || path.find('\\') != std::string::npos ||
        path.find('\0') != std::string::npos) return false;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t end = path.find('/', start);
        const std::string_view segment(path.data() + start,
            (end == std::string::npos ? path.size() : end) - start);
        if (segment.empty() || segment == "." || segment == "..") return false;
        if (end == std::string::npos) break;
        start = end + 1U;
    }
    return true;
}

}  // namespace

StgMap02ManifestResult StgMap02ManifestReader::Read(
    const std::span<const std::byte> bytes,
    StgMap02Manifest& destination) {
    Reader reader(bytes);
    if (!reader.Magic("STGMAP02", 8U)) return {StgMap02ManifestCode::kInvalidMagic, 0};

    std::uint16_t version = 0, header_bytes = 0;
    std::uint32_t flags = 0, province_count = 0, terrain_count = 0;
    std::uint32_t chunk_count = 0, reserved = 0;
    double min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    std::uint64_t province_offset64 = 0;
    std::uint32_t terrain_offset32 = 0, chunk_offset32 = 0;
    if (!reader.U16(version) || !reader.U16(header_bytes) || !reader.U32(flags) ||
        !reader.U32(province_count) || !reader.U32(terrain_count) ||
        !reader.U32(chunk_count) || !reader.U32(reserved) ||
        !reader.F64(min_x) || !reader.F64(min_y) || !reader.F64(max_x) ||
        !reader.F64(max_y) || !reader.U64(province_offset64) ||
        !reader.U32(terrain_offset32) || !reader.U32(chunk_offset32)) {
        return {StgMap02ManifestCode::kTruncatedData, 0};
    }
    if (version != kLegacyVersion && version != kSha256Version)
        return {StgMap02ManifestCode::kUnsupportedVersion, 0};
    if (header_bytes != kHeaderBytes || flags != 0U || reserved != 0U ||
        province_count == 0U || province_count > kMaxProvinces ||
        terrain_count == 0U || terrain_count > kMaxTerrains ||
        chunk_count == 0U || chunk_count > kMaxChunks ||
        !std::isfinite(min_x) || !std::isfinite(min_y) ||
        !std::isfinite(max_x) || !std::isfinite(max_y) ||
        !(max_x > min_x) || !(max_y > min_y) ||
        province_offset64 > std::numeric_limits<std::size_t>::max()) {
        return {StgMap02ManifestCode::kInvalidHeader, 0};
    }

    const auto province_offset = static_cast<std::size_t>(province_offset64);
    const std::size_t chunk_record_bytes = version == kSha256Version
        ? kSha256ChunkRecordBytes : kLegacyChunkRecordBytes;
    std::size_t terrain_offset = 0, chunk_offset = 0, path_offset = 0;
    if (!AddMul(province_offset, province_count, kProvinceRecordBytes, terrain_offset) ||
        !AddMul(terrain_offset, terrain_count, kTerrainRecordBytes, chunk_offset) ||
        !AddMul(chunk_offset, chunk_count, chunk_record_bytes, path_offset) ||
        province_offset != kHeaderBytes || terrain_offset32 != terrain_offset ||
        chunk_offset32 != chunk_offset || path_offset > bytes.size()) {
        return {StgMap02ManifestCode::kInvalidSectionLayout, 0};
    }

    Reader sections(bytes);
    if (!sections.Seek(province_offset)) return {StgMap02ManifestCode::kInvalidSectionLayout, 0};
    for (std::uint32_t i = 0; i < province_count; ++i) {
        std::uint32_t id = 0, province_flags = 0;
        if (!sections.U32(id) || !sections.U32(province_flags))
            return {StgMap02ManifestCode::kTruncatedData, i};
        if (id != i || province_flags != 0U)
            return {StgMap02ManifestCode::kInvalidProvinceDirectory, i};
    }

    StgMap02Manifest parsed;
    parsed.province_count = province_count;
    parsed.world_min_x = min_x; parsed.world_min_y = min_y;
    parsed.world_max_x = max_x; parsed.world_max_y = max_y;
    parsed.terrains.reserve(terrain_count);
    if (!sections.Seek(terrain_offset))
        return {StgMap02ManifestCode::kInvalidSectionLayout, 0};
    std::uint16_t previous_terrain = 0;
    for (std::uint32_t i = 0; i < terrain_count; ++i) {
        StgMap02Terrain terrain;
        if (!sections.U16(terrain.id) || !sections.U16(terrain.movement_cost) ||
            !sections.I16(terrain.elevation) || !sections.U16(terrain.flags) ||
            !sections.U32(terrain.rgba))
            return {StgMap02ManifestCode::kTruncatedData, i};
        if ((i != 0U && terrain.id <= previous_terrain))
            return {StgMap02ManifestCode::kInvalidTerrainTable, i};
        previous_terrain = terrain.id;
        parsed.terrains.push_back(terrain);
    }

    if (!sections.Seek(chunk_offset))
        return {StgMap02ManifestCode::kInvalidSectionLayout, 0};
    parsed.chunks.reserve(chunk_count);
    std::set<std::string> paths;
    std::set<std::tuple<std::uint8_t, std::int32_t, std::int32_t>> keys;
    std::tuple<std::uint8_t, std::int32_t, std::int32_t> previous_key{};
    for (std::uint32_t i = 0; i < chunk_count; ++i) {
        std::uint8_t lod = 0, chunk_flags = 0;
        std::uint16_t reserved16 = 0, path_bytes = 0, reserved2 = 0;
        std::int32_t grid_x = 0, grid_y = 0;
        float cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
        std::uint32_t path_rel = 0, encoded = 0, decoded = 0, crc = 0;
        Sha256Digest sha256{};
        if (!sections.U8(lod) || !sections.U8(chunk_flags) || !sections.U16(reserved16) ||
            !sections.I32(grid_x) || !sections.I32(grid_y) ||
            !sections.F32(cx0) || !sections.F32(cy0) || !sections.F32(cx1) ||
            !sections.F32(cy1) || !sections.U32(path_rel) || !sections.U16(path_bytes) ||
            !sections.U16(reserved2) || !sections.U32(encoded) ||
            !sections.U32(decoded) || !sections.U32(crc))
            return {StgMap02ManifestCode::kTruncatedData, i};
        const auto key = std::tuple{lod, grid_y, grid_x};
        const double eps = 1e-4;
        if (lod > 2U || chunk_flags != 0U || reserved16 != 0U || reserved2 != 0U ||
            !std::isfinite(cx0) || !std::isfinite(cy0) ||
            !std::isfinite(cx1) || !std::isfinite(cy1) ||
            !(cx1 > cx0) || !(cy1 > cy0) ||
            static_cast<double>(cx0) < min_x - eps || static_cast<double>(cy0) < min_y - eps ||
            static_cast<double>(cx1) > max_x + eps || static_cast<double>(cy1) > max_y + eps ||
            path_bytes == 0U || path_bytes > 1024U || encoded == 0U ||
            encoded != decoded || (i != 0U && key <= previous_key) ||
            !keys.insert(std::tuple{lod, grid_x, grid_y}).second) {
            return {StgMap02ManifestCode::kInvalidChunkDirectory, i};
        }
        if (version == kSha256Version) {
            for (std::size_t digest_byte = 0; digest_byte < sha256.size(); ++digest_byte) {
                std::uint8_t value = 0;
                if (!sections.U8(value))
                    return {StgMap02ManifestCode::kTruncatedData, i};
                sha256[digest_byte] = static_cast<std::byte>(value);
            }
        }
        previous_key = key;
        const std::size_t path_begin = path_offset + path_rel;
        if (path_begin < path_offset || path_begin > bytes.size() ||
            path_bytes > bytes.size() - path_begin)
            return {StgMap02ManifestCode::kInvalidPath, i};
        std::string path;
        path.reserve(path_bytes);
        for (std::size_t j = 0; j < path_bytes; ++j)
            path.push_back(static_cast<char>(std::to_integer<unsigned char>(bytes[path_begin + j])));
        if (!SafeRelativePath(path) || !paths.insert(path).second)
            return {StgMap02ManifestCode::kInvalidPath, i};

        StgMap02Chunk chunk{lod, grid_x, grid_y, cx0, cy0, cx1, cy1,
                            std::move(path), encoded, decoded, crc};
        chunk.sha256 = sha256;
        chunk.has_sha256 = version == kSha256Version;
        parsed.chunks.push_back(std::move(chunk));
    }

    destination = std::move(parsed);
    return {};
}

}  // namespace strategos::map
