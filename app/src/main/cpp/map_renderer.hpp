#pragma once

#include "strategos/map/map_mesh_builder.hpp"
#include "strategos/map/map_camera.hpp"
#include "strategos/map/province_hit_tester.hpp"
#include "strategos/map/stgmap02_chunk_cache.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"

#include <GLES3/gl3.h>

#include <atomic>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace strategos::android {

class NativeMapRenderer final {
public:
    NativeMapRenderer() = default;
    ~NativeMapRenderer();

    NativeMapRenderer(const NativeMapRenderer&) = delete;
    NativeMapRenderer& operator=(const NativeMapRenderer&) = delete;

    [[nodiscard]] bool Initialize(strategos::map::MapDataset dataset, const strategos::map::MapRenderMesh& mesh);
    [[nodiscard]] bool InitializeStgMap02(const strategos::map::StgMap02Manifest& manifest);
    void Resize(std::int32_t width, std::int32_t height) noexcept;
    void SetCamera(float zoom, float pan_x, float pan_y) noexcept;
    void SetSelectedProvince(std::int32_t province_id) noexcept;
    [[nodiscard]] strategos::map::CameraPanLimits GetCameraPanLimits(
        float zoom) const noexcept;
    void Draw() noexcept;
    // Draws available STGMAP02 chunks over the STGMAP01 fallback. Returns true
    // when another cached chunk can be uploaded on the next render frame.
    [[nodiscard]] bool DrawStgMap02(
        const strategos::map::StgMap02Manifest& manifest,
        strategos::map::StgMap02ChunkCache& cpu_cache,
        std::span<const std::uint32_t> visible_chunks) noexcept;
    [[nodiscard]] std::int32_t HitTestScreen(float pixel_x, float pixel_y) const noexcept;
    [[nodiscard]] std::vector<std::int32_t> VisibleProvinceScreenBounds(
        const strategos::map::StgMap02Manifest& manifest,
        strategos::map::StgMap02ChunkCache& cpu_cache,
        std::span<const std::uint32_t> visible_chunks) const;
    [[nodiscard]] std::int32_t HitTestStgMap02Screen(
        float pixel_x, float pixel_y,
        const strategos::map::StgMap02Manifest& manifest,
        strategos::map::StgMap02ChunkCache& cpu_cache,
        std::span<const std::uint32_t> visible_chunks) const noexcept;
    void Shutdown() noexcept;
    void AbandonContext() noexcept;

private:
    [[nodiscard]] bool CreateProgram() noexcept;
    void DestroyProgram() noexcept;
    void RebuildSelectedProvinceOutline(std::int32_t province_id) noexcept;
    struct StgMap02GpuChunk final {
        GLuint vertex_buffer = 0;
        GLuint index_buffer = 0;
        GLuint boundary_buffer = 0;
        GLsizei index_count = 0;
        GLsizei boundary_index_count = 0;
        std::size_t bytes = 0;
        std::uint64_t last_use = 0;
    };
    [[nodiscard]] bool UploadStgMap02Chunk(
        std::uint32_t chunk_index,
        const strategos::map::MapRenderMesh& mesh,
        std::span<const std::uint32_t> visible_chunks);
    void DeleteStgMap02GpuChunk(StgMap02GpuChunk& chunk) noexcept;

    GLuint program_ = 0;
    GLuint vertex_array_ = 0;
    GLuint fill_buffer_ = 0;
    GLuint index_buffer_ = 0;
    GLuint boundary_index_buffer_ = 0;
    GLuint selected_boundary_buffer_ = 0;
    GLsizei selected_boundary_vertex_count_ = 0;
    std::atomic<std::int32_t> selected_province_id_{-1};
    std::atomic<bool> selected_outline_dirty_{true};
    GLsizei index_count_ = 0;
    GLsizei boundary_index_count_ = 0;
    GLint map_min_location_ = -1;
    GLint map_size_location_ = -1;
    GLint map_correction_location_ = -1;
    GLint boundary_factor_location_ = -1;
    GLint camera_zoom_location_ = -1;
    GLint camera_pan_location_ = -1;
    float camera_zoom_ = 1.0F;
    float camera_pan_x_ = 0.0F;
    float camera_pan_y_ = 0.0F;
    float map_min_x_ = 0.0F;
    float map_min_y_ = 0.0F;
    float map_size_x_ = 1.0F;
    float map_size_y_ = 1.0F;
    float viewport_aspect_ = 1.0F;
    std::int32_t viewport_width_ = 0;
    std::int32_t viewport_height_ = 0;
    strategos::map::MapDataset dataset_;
    strategos::map::ProvinceHitTester hit_tester_;
    bool ready_ = false;
    static constexpr std::size_t kStgMap02GpuBudgetBytes = 24U * 1024U * 1024U;
    std::unordered_map<std::uint32_t, StgMap02GpuChunk> stgmap02_gpu_chunks_;
    std::size_t stgmap02_gpu_resident_bytes_ = 0;
    std::uint64_t stgmap02_gpu_clock_ = 0;
};

}  // namespace strategos::android
