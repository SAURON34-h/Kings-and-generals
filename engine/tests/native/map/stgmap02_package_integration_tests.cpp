#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "mapbox/earcut.hpp"
#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgtop02_topology_reader.hpp"

namespace {
using namespace strategos::map;

bool PointInRing(const StgMap02ChunkData& chunk, const StgMap02Ring& ring, float x, float y) {
    bool inside = false;
    for (std::uint32_t i = 0, j = ring.vertex_count - 1U; i < ring.vertex_count; j = i++) {
        const auto& a = chunk.vertices[ring.first_vertex + i];
        const auto& b = chunk.vertices[ring.first_vertex + j];
        if (((a.y > y) != (b.y > y)) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside;
}

double RingArea(const StgMap02ChunkData& chunk, const StgMap02Ring& ring) {
    double area = 0.0;
    for (std::uint32_t i = 0; i < ring.vertex_count; ++i) {
        const auto& a = chunk.vertices[ring.first_vertex + i];
        const auto& b = chunk.vertices[ring.first_vertex + (i + 1U) % ring.vertex_count];
        area += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
    }
    return std::abs(area * 0.5);
}

bool ValidateFragmentTriangulation(
    const StgMap02ChunkData& chunk, const StgMap02Fragment& fragment,
    std::uint32_t chunk_index, std::uint8_t lod) {
    std::vector<bool> assigned(fragment.ring_count, false);
    double expected_area = 0.0;
    double triangle_area = 0.0;
    for (std::uint32_t outer_offset = 0; outer_offset < fragment.ring_count; ++outer_offset) {
        const auto& outer = chunk.rings[fragment.first_ring + outer_offset];
        if (outer.flags == 1U) continue;
        std::vector<std::vector<std::array<double, 2>>> polygon;
        std::vector<std::uint32_t> global_indices;
        const auto append = [&](const StgMap02Ring& ring) {
            std::vector<std::array<double, 2>> coordinates;
            coordinates.reserve(ring.vertex_count);
            for (std::uint32_t i = 0; i < ring.vertex_count; ++i) {
                const auto global = ring.first_vertex + i;
                const auto& point = chunk.vertices[global];
                coordinates.push_back({static_cast<double>(point.x), static_cast<double>(point.y)});
                global_indices.push_back(global);
            }
            polygon.push_back(std::move(coordinates));
        };
        append(outer);
        expected_area += RingArea(chunk, outer);
        for (std::uint32_t hole_offset = 0; hole_offset < fragment.ring_count; ++hole_offset) {
            const auto& hole = chunk.rings[fragment.first_ring + hole_offset];
            if (hole.flags != 1U || assigned[hole_offset]) continue;
            const auto& first = chunk.vertices[hole.first_vertex];
            if (PointInRing(chunk, outer, first.x, first.y)) {
                append(hole);
                expected_area -= RingArea(chunk, hole);
                assigned[hole_offset] = true;
            }
        }
        const auto indices = mapbox::earcut<std::uint32_t>(polygon);
        if (indices.empty() || indices.size() % 3U != 0U) {
            std::cerr << "triangulation failed province=" << fragment.province_id
                      << " chunk=" << chunk_index << " lod=" << static_cast<unsigned>(lod) << '\n';
            return false;
        }
        for (std::size_t i = 0; i < indices.size(); i += 3U) {
            if (indices[i] >= global_indices.size() ||
                indices[i + 1U] >= global_indices.size() ||
                indices[i + 2U] >= global_indices.size()) return false;
            const auto& a = chunk.vertices[global_indices[indices[i]]];
            const auto& b = chunk.vertices[global_indices[indices[i + 1U]]];
            const auto& c = chunk.vertices[global_indices[indices[i + 2U]]];
            const double cross = (static_cast<double>(b.x) - a.x) * (static_cast<double>(c.y) - a.y) -
                                 (static_cast<double>(b.y) - a.y) * (static_cast<double>(c.x) - a.x);
            triangle_area += std::abs(cross) * 0.5;
        }
    }
    for (std::uint32_t i = 0; i < fragment.ring_count; ++i) {
        if (chunk.rings[fragment.first_ring + i].flags == 1U && !assigned[i]) {
            std::cerr << "unassigned hole province=" << fragment.province_id
                      << " chunk=" << chunk_index << " lod=" << static_cast<unsigned>(lod) << '\n';
            return false;
        }
    }
    const double tolerance = std::max(1.0e-7, expected_area * 2.0e-5);
    if (!(expected_area > 0.0) || std::abs(triangle_area - expected_area) > tolerance) {
        std::cerr << "area mismatch province=" << fragment.province_id << " chunk=" << chunk_index
                  << " lod=" << static_cast<unsigned>(lod) << " expected=" << expected_area
                  << " triangulated=" << triangle_area << " tolerance=" << tolerance << '\n';
        return false;
    }
    return true;
}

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
} // namespace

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
            if (static_cast<std::uint64_t>(fragment.first_ring) + fragment.ring_count > chunk.rings.size())
                return Fail("fragment ring range invalid") ? 0 : 2;
            if (!ValidateFragmentTriangulation(chunk, fragment, i, entry.lod))
                return Fail("Earcut triangulation or area validation failed") ? 0 : 2;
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
    std::cout << "STGMAP02 package integration and per-fragment Earcut area checks passed: provinces=" << expected
              << " chunks=" << manifest.chunks.size()
              << " directed_edges=" << topology.edges.size()
              << " fragments=" << fragments << " vertices=" << vertices
              << " chunk_bytes=" << chunk_file_bytes << " read_ms=" << elapsed << '\n';
    return 0;
}
