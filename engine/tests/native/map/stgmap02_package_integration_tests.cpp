#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgtop02_topology_reader.hpp"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
namespace {
using namespace strategos::map;
bool ReadBytes(const std::filesystem::path& path, std::vector<std::byte>& out) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::vector<char> raw((std::istreambuf_iterator<char>(input)), {});
    out.resize(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i)
        out[i] = static_cast<std::byte>(static_cast<unsigned char>(raw[i]));
    return input.good() || input.eof();
}
bool Fail(const std::string& message) {
    std::cerr << "FAILED: " << message << '\n';
    return false;
}
}
int main(int argc, char** argv) {
    if (argc != 3) return Fail("usage: package_integration <package-dir> <expected-provinces>") ? 0 : 2;
    const std::filesystem::path root(argv[1]);
    const auto expected = static_cast<std::uint32_t>(std::stoul(argv[2]));
    std::vector<std::byte> manifest_bytes;
    if (!ReadBytes(root / "map.stgmap2", manifest_bytes)) return Fail("manifest missing") ? 0 : 2;
    StgMap02Manifest manifest;
    if (!StgMap02ManifestReader::Read(manifest_bytes, manifest).ok())
        return Fail("manifest reader rejected compiler output") ? 0 : 2;
    if (manifest.province_count != expected) return Fail("province count mismatch") ? 0 : 2;
    for (const auto& entry : manifest.chunks)
        if (!entry.has_sha256) return Fail("compiler output lacks per-chunk SHA-256") ? 0 : 2;
    std::vector<std::byte> topology_bytes;
    if (!ReadBytes(root / "topology.stgt", topology_bytes)) return Fail("topology missing") ? 0 : 2;
    StgTop02Topology topology;
    if (!StgTop02TopologyReader::Read(topology_bytes, expected, topology).ok())
        return Fail("topology reader rejected compiler output") ? 0 : 2;
    std::vector<std::vector<bool>> seen_by_lod(2, std::vector<bool>(expected, false));
    std::uint64_t fragments = 0, vertices = 0, chunk_file_bytes = 0;
    const auto started = std::chrono::steady_clock::now();
    std::vector<std::byte> first_chunk;
    for (std::uint32_t i = 0; i < manifest.chunks.size(); ++i) {
        const auto& entry = manifest.chunks[i];
        std::vector<std::byte> bytes;
        if (!ReadBytes(root / entry.path, bytes)) return Fail("chunk missing: " + entry.path) ? 0 : 2;
        if (i == 0) first_chunk = bytes;
        StgMap02ChunkData chunk;
        if (!StgMap02ChunkReader::Read(bytes, manifest, i, chunk).ok())
            return Fail("chunk reader rejected: " + entry.path) ? 0 : 2;
        chunk_file_bytes += bytes.size();
        fragments += chunk.fragments.size();
        vertices += chunk.vertices.size();
        if (entry.lod >= seen_by_lod.size()) return Fail("unexpected LOD index") ? 0 : 2;
        for (const auto& fragment : chunk.fragments) {
            if (fragment.province_id >= expected) return Fail("fragment province out of range") ? 0 : 2;
            seen_by_lod[entry.lod][fragment.province_id] = true;
        }
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    for (std::uint32_t lod = 0; lod < seen_by_lod.size(); ++lod) {
        for (std::uint32_t id = 0; id < expected; ++id) {
            if (!seen_by_lod[lod][id])
                return Fail("province absent from LOD " + std::to_string(lod) +
                            ": " + std::to_string(id)) ? 0 : 2;
        }
    }
    if (first_chunk.size() < 2) return Fail("first chunk unexpectedly short") ? 0 : 2;
    auto corrupted = first_chunk;
    corrupted.back() ^= std::byte{1};
    StgMap02ChunkData rejected;
    if (StgMap02ChunkReader::Read(corrupted, manifest, 0, rejected).code !=
        StgMap02ChunkCode::kCrcMismatch) return Fail("corrupt chunk was not rejected by CRC") ? 0 : 2;
    auto truncated = first_chunk;
    truncated.pop_back();
    if (StgMap02ChunkReader::Read(truncated, manifest, 0, rejected).code !=
        StgMap02ChunkCode::kInvalidLength) return Fail("truncated chunk was not rejected") ? 0 : 2;
    std::cout << "STGMAP02 package integration passed: provinces=" << expected
              << " chunks=" << manifest.chunks.size()
              << " directed_edges=" << topology.edges.size()
              << " fragments=" << fragments << " vertices=" << vertices
              << " chunk_bytes=" << chunk_file_bytes << " read_ms=" << elapsed << '\n';
    return 0;
}