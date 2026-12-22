#pragma once

#include "strategos/map/map_mesh_builder.hpp"
#include "strategos/map/map_camera.hpp"

#include <GLES3/gl3.h>

#include <cstdint>

namespace strategos::android {

class NativeMapRenderer final {
public:
    NativeMapRenderer() = default;
    ~NativeMapRenderer();

    NativeMapRenderer(const NativeMapRenderer&) = delete;
    NativeMapRenderer& operator=(const NativeMapRenderer&) = delete;

    [[nodiscard]] bool Initialize(const strategos::map::MapRenderMesh& mesh);
    void Resize(std::int32_t width, std::int32_t height) noexcept;
    void SetCamera(float zoom, float pan_x, float pan_y) noexcept;
    [[nodiscard]] strategos::map::CameraPanLimits GetCameraPanLimits(
        float zoom) const noexcept;
    void Draw() noexcept;
    void Shutdown() noexcept;
    void AbandonContext() noexcept;

private:
    [[nodiscard]] bool CreateProgram() noexcept;
    void DestroyProgram() noexcept;

    GLuint program_ = 0;
    GLuint vertex_array_ = 0;
    GLuint fill_buffer_ = 0;
    GLuint index_buffer_ = 0;
    GLuint boundary_index_buffer_ = 0;
    GLsizei index_count_ = 0;
    GLsizei boundary_index_count_ = 0;
    GLint map_min_location_ = -1;
    GLint map_size_location_ = -1;
    GLint viewport_aspect_location_ = -1;
    GLint map_aspect_location_ = -1;
    GLint elevation_scale_location_ = -1;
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
    bool ready_ = false;
};

}  // namespace strategos::android
