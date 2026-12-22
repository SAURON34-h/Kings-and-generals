#include "map_renderer.hpp"
#include "strategos/map/map_camera.hpp"
#include <cmath>
#include <utility>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

namespace strategos::android {
namespace {

constexpr char kVertexShader[] = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPosition;
layout(location = 1) in float aElevation;
layout(location = 2) in vec4 aColor;

uniform vec2 uMapMin;
uniform vec2 uMapSize;
uniform vec2 uMapCorrection;
uniform float uCameraZoom;
uniform vec2 uCameraPan;

out vec4 vColor;
out float vShade;

void main() {
    vec2 normalizedPosition = (aPosition - uMapMin) / uMapSize;
    vec2 clipPosition = normalizedPosition * 2.0 - 1.0;

    clipPosition *= uMapCorrection;
    // Geographic latitude increases northward and clip-space Y increases upward.
    // Elevation affects shading only; shared province boundaries must stay coincident.
    clipPosition = clipPosition * uCameraZoom + uCameraPan;

    gl_Position = vec4(clipPosition, 0.0, 1.0);
    vColor = aColor;
    vShade = clamp(0.88 + normalizedPosition.y * 0.10 +
                   aElevation * 0.012, 0.65, 1.15);
}
)";

constexpr char kFragmentShader[] = R"(#version 300 es
precision mediump float;
in vec4 vColor;
in float vShade;
uniform float uBoundaryFactor;
out vec4 fragmentColor;

void main() {
    fragmentColor = vec4(vColor.rgb * vShade * uBoundaryFactor, vColor.a);
}
)";

[[nodiscard]] GLuint CompileShader(const GLenum type, const char* source) noexcept {
    const GLuint shader = glCreateShader(type);
    if (shader == 0) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

}  // namespace

NativeMapRenderer::~NativeMapRenderer() = default;

bool NativeMapRenderer::CreateProgram() noexcept {
    const GLuint vertex_shader = CompileShader(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment_shader = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
    if (vertex_shader == 0 || fragment_shader == 0) {
        if (vertex_shader != 0) glDeleteShader(vertex_shader);
        if (fragment_shader != 0) glDeleteShader(fragment_shader);
        return false;
    }
    program_ = glCreateProgram();
    if (program_ == 0) {
        glDeleteShader(vertex_shader);
        glDeleteShader(fragment_shader);
        return false;
    }
    glAttachShader(program_, vertex_shader);
    glAttachShader(program_, fragment_shader);
    glLinkProgram(program_);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);
    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        DestroyProgram();
        return false;
    }
    map_min_location_ = glGetUniformLocation(program_, "uMapMin");
    map_size_location_ = glGetUniformLocation(program_, "uMapSize");
    map_correction_location_ = glGetUniformLocation(program_, "uMapCorrection");
    boundary_factor_location_ = glGetUniformLocation(program_, "uBoundaryFactor");
    camera_zoom_location_ = glGetUniformLocation(program_, "uCameraZoom");
    camera_pan_location_ = glGetUniformLocation(program_, "uCameraPan");
    return map_min_location_ >= 0 && map_size_location_ >= 0 &&
           map_correction_location_ >= 0 && boundary_factor_location_ >= 0 &&
           camera_zoom_location_ >= 0 && camera_pan_location_ >= 0;
}

void NativeMapRenderer::DestroyProgram() noexcept {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

bool NativeMapRenderer::Initialize(strategos::map::MapDataset dataset, const strategos::map::MapRenderMesh& mesh) {
    Shutdown();
    if (mesh.fill_vertices.empty() || mesh.fill_indices.empty() ||
        mesh.fill_vertices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.fill_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.boundary_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        return false;
    }
    float min_x = mesh.fill_vertices.front().x;
    float max_x = min_x;
    float min_y = mesh.fill_vertices.front().y;
    float max_y = min_y;
    for (const auto& vertex : mesh.fill_vertices) {
        min_x = std::min(min_x, vertex.x);
        max_x = std::max(max_x, vertex.x);
        min_y = std::min(min_y, vertex.y);
        max_y = std::max(max_y, vertex.y);
    }
    dataset_ = std::move(dataset);
    if (!hit_tester_.Build(dataset_)) return false;
    map_min_x_ = min_x;
    map_min_y_ = min_y;
    map_size_x_ = std::max(max_x - min_x, 1.0e-4F);
    map_size_y_ = std::max(max_y - min_y, 1.0e-4F);
    if (!CreateProgram()) {
        Shutdown();
        return false;
    }
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &fill_buffer_);
    glGenBuffers(1, &index_buffer_);
    glGenBuffers(1, &boundary_index_buffer_);
    glGenBuffers(1, &selected_boundary_buffer_);
    if (vertex_array_ == 0 || fill_buffer_ == 0 || index_buffer_ == 0 ||
        boundary_index_buffer_ == 0 || selected_boundary_buffer_ == 0) {
        Shutdown();
        return false;
    }
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.fill_vertices.size() * sizeof(strategos::map::MapRenderVertex)),
        mesh.fill_vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.fill_indices.size() * sizeof(std::uint32_t)),
        mesh.fill_indices.data(), GL_STATIC_DRAW);
    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, boundary_index_buffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.boundary_indices.size() * sizeof(std::uint32_t)),
        mesh.boundary_indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    index_count_ = static_cast<GLsizei>(mesh.fill_indices.size());
    boundary_index_count_ = static_cast<GLsizei>(mesh.boundary_indices.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    selected_boundary_vertex_count_ = 0;
    ready_ = glGetError() == GL_NO_ERROR;
    if (!ready_) Shutdown();
    return ready_;
}

void NativeMapRenderer::Resize(const std::int32_t width, const std::int32_t height) noexcept {
    if (width <= 0 || height <= 0) return;
    viewport_width_ = width;
    viewport_height_ = height;
    glViewport(0, 0, width, height);
    viewport_aspect_ = static_cast<float>(width) / static_cast<float>(height);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

void NativeMapRenderer::SetCamera(const float zoom, const float pan_x, const float pan_y) noexcept {
    camera_zoom_ = std::clamp(zoom, 1.0F, strategos::map::kMaximumCameraZoom);
    camera_pan_x_ = std::clamp(pan_x, -1.0F, 1.0F);
    camera_pan_y_ = std::clamp(pan_y, -1.0F, 1.0F);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

strategos::map::CameraPanLimits NativeMapRenderer::GetCameraPanLimits(
    const float zoom) const noexcept {
    return strategos::map::ComputeCameraPanLimits(
        map_size_x_ / map_size_y_, viewport_aspect_, zoom);
}

void NativeMapRenderer::SetSelectedProvince(const std::int32_t province_id) noexcept {
    selected_province_id_.store(province_id, std::memory_order_release);
    selected_outline_dirty_.store(true, std::memory_order_release);
}

void NativeMapRenderer::RebuildSelectedProvinceOutline(const std::int32_t province_id) noexcept {
    if (!ready_ || selected_boundary_buffer_ == 0) return;
    std::vector<strategos::map::MapRenderVertex> outline;
    if (province_id >= 0 && viewport_width_ > 0 && viewport_height_ > 0 &&
        static_cast<std::size_t>(province_id) < dataset_.province_map().province_count()) {
        const auto correction = strategos::map::ComputeMapAspectCorrection(
            map_size_x_ / map_size_y_, viewport_aspect_);
        const float scale_x = correction.x * camera_zoom_ * static_cast<float>(viewport_width_);
        const float scale_y = correction.y * camera_zoom_ * static_cast<float>(viewport_height_);
        if (scale_x > 0.0F && scale_y > 0.0F) {
            constexpr float half_width_pixels = 1.5F;
            const auto make_vertex = [](const float x, const float y) {
                strategos::map::MapRenderVertex vertex{};
                vertex.x = x;
                vertex.y = y;
                vertex.red = 1.0F;
                vertex.green = 0.88F;
                vertex.blue = 0.12F;
                vertex.alpha = 1.0F;
                return vertex;
            };
            for (const auto& ring : dataset_.Rings(
                     static_cast<strategos::map::ProvinceId>(province_id))) {
                const auto vertices = dataset_.Vertices(ring);
                if (vertices.size() < 2) continue;
                for (std::size_t i = 0; i < vertices.size(); ++i) {
                    const auto& a = vertices[i];
                    const auto& b = vertices[(i + 1) % vertices.size()];
                    const float dx = (b.x - a.x) / map_size_x_ * scale_x;
                    const float dy = (b.y - a.y) / map_size_y_ * scale_y;
                    const float length = std::hypot(dx, dy);
                    if (!(length > 1.0e-5F)) continue;
                    const float nx = -dy / length * half_width_pixels;
                    const float ny =  dx / length * half_width_pixels;
                    const float ox = nx * map_size_x_ / scale_x;
                    const float oy = ny * map_size_y_ / scale_y;
                    const auto ap = make_vertex(a.x + ox, a.y + oy);
                    const auto am = make_vertex(a.x - ox, a.y - oy);
                    const auto bp = make_vertex(b.x + ox, b.y + oy);
                    const auto bm = make_vertex(b.x - ox, b.y - oy);
                    outline.insert(outline.end(), {ap, am, bp, bp, am, bm});
                }
            }
        }
    }
    if (outline.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        selected_boundary_vertex_count_ = 0;
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(outline.size() * sizeof(strategos::map::MapRenderVertex)),
        outline.empty() ? nullptr : outline.data(), GL_DYNAMIC_DRAW);
    selected_boundary_vertex_count_ = static_cast<GLsizei>(outline.size());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void NativeMapRenderer::Draw() noexcept {
    if (!ready_) return;
    if (selected_outline_dirty_.exchange(false, std::memory_order_acq_rel)) {
        RebuildSelectedProvinceOutline(selected_province_id_.load(std::memory_order_acquire));
    }
    glClearColor(0.035F, 0.075F, 0.105F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program_);
    glUniform2f(map_min_location_, map_min_x_, map_min_y_);
    glUniform2f(map_size_location_, map_size_x_, map_size_y_);
    const auto aspect_correction = strategos::map::ComputeMapAspectCorrection(
        map_size_x_ / map_size_y_, viewport_aspect_);
    glUniform2f(map_correction_location_, aspect_correction.x, aspect_correction.y);
    glUniform1f(camera_zoom_location_, camera_zoom_);
    const auto pan_limits = GetCameraPanLimits(camera_zoom_);
    glUniform2f(camera_pan_location_,
        strategos::map::CameraPanFractionToClip(camera_pan_x_, pan_limits.x),
        strategos::map::CameraPanFractionToClip(camera_pan_y_, pan_limits.y));
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vertex_array_);
    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glUniform1f(boundary_factor_location_, 1.0F);
    glDrawElements(GL_TRIANGLES, index_count_, GL_UNSIGNED_INT, nullptr);
    if (boundary_index_count_ > 0) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, boundary_index_buffer_);
        glUniform1f(boundary_factor_location_, 0.38F);
        glDrawElements(GL_LINES, boundary_index_count_, GL_UNSIGNED_INT, nullptr);
    }
    if (selected_boundary_vertex_count_ > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, selected_boundary_buffer_);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
        glUniform1f(boundary_factor_location_, 1.0F);
        glDrawArrays(GL_TRIANGLES, 0, selected_boundary_vertex_count_);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
}


std::int32_t NativeMapRenderer::HitTestScreen(
    const float pixel_x, const float pixel_y) const noexcept {
    if (!ready_ || viewport_width_ <= 0 || viewport_height_ <= 0 ||
        !std::isfinite(pixel_x) || !std::isfinite(pixel_y) ||
        pixel_x < 0.0F || pixel_y < 0.0F ||
        pixel_x >= static_cast<float>(viewport_width_) ||
        pixel_y >= static_cast<float>(viewport_height_)) return -1;
    const float clip_x = 2.0F * pixel_x / static_cast<float>(viewport_width_) - 1.0F;
    const float clip_y = 1.0F - 2.0F * pixel_y / static_cast<float>(viewport_height_);
    const auto correction = strategos::map::ComputeMapAspectCorrection(
        map_size_x_ / map_size_y_, viewport_aspect_);
    const auto limits = GetCameraPanLimits(camera_zoom_);
    const float pan_x = strategos::map::CameraPanFractionToClip(camera_pan_x_, limits.x);
    const float pan_y = strategos::map::CameraPanFractionToClip(camera_pan_y_, limits.y);
    const float normalized_x = (((clip_x - pan_x) / camera_zoom_) / correction.x + 1.0F) * 0.5F;
    const float normalized_y = (((clip_y - pan_y) / camera_zoom_) / correction.y + 1.0F) * 0.5F;
    const strategos::map::MapPoint point{
        map_min_x_ + normalized_x * map_size_x_,
        map_min_y_ + normalized_y * map_size_y_
    };
    strategos::map::ProvinceId id = 0;
    return hit_tester_.HitTest(dataset_, point.x, point.y, id)
        ? static_cast<std::int32_t>(id) : -1;
}

void NativeMapRenderer::AbandonContext() noexcept {
    ready_ = false;
    program_ = 0;
    vertex_array_ = 0;
    fill_buffer_ = 0;
    index_buffer_ = 0;
    boundary_index_buffer_ = 0;
    selected_boundary_buffer_ = 0;
    selected_boundary_vertex_count_ = 0;
    index_count_ = 0;
    boundary_index_count_ = 0;
}

void NativeMapRenderer::Shutdown() noexcept {
    ready_ = false;
    const bool context_available = glGetString(GL_VERSION) != nullptr;
    if (!context_available) {
        boundary_index_buffer_ = 0;
        selected_boundary_buffer_ = 0;
        selected_boundary_vertex_count_ = 0;
        index_buffer_ = 0;
        fill_buffer_ = 0;
        vertex_array_ = 0;
        program_ = 0;
        index_count_ = 0;
        boundary_index_count_ = 0;
        return;
    }
    if (boundary_index_buffer_ != 0) {
        glDeleteBuffers(1, &boundary_index_buffer_);
        boundary_index_buffer_ = 0;
    }
    if (selected_boundary_buffer_ != 0) {
        glDeleteBuffers(1, &selected_boundary_buffer_);
        selected_boundary_buffer_ = 0;
    }
    selected_boundary_vertex_count_ = 0;
    if (index_buffer_ != 0) {
        glDeleteBuffers(1, &index_buffer_);
        index_buffer_ = 0;
    }
    if (fill_buffer_ != 0) {
        glDeleteBuffers(1, &fill_buffer_);
        fill_buffer_ = 0;
    }
    if (vertex_array_ != 0) {
        glDeleteVertexArrays(1, &vertex_array_);
        vertex_array_ = 0;
    }
    DestroyProgram();
    index_count_ = 0;
    boundary_index_count_ = 0;
}

}  // namespace strategos::android
