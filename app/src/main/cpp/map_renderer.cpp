#include "map_renderer.hpp"
#include "strategos/map/map_camera.hpp"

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
uniform float uViewportAspect;
uniform float uMapAspect;
uniform float uElevationScale;
uniform float uCameraZoom;
uniform vec2 uCameraPan;

out vec4 vColor;
out float vShade;

void main() {
    vec2 normalizedPosition = (aPosition - uMapMin) / uMapSize;
    vec2 clipPosition = normalizedPosition * 2.0 - 1.0;

    float correctionX = min(1.0, uViewportAspect / uMapAspect);
    float correctionY = min(1.0, uMapAspect / uViewportAspect);
    clipPosition *= vec2(correctionX, correctionY);
    // GeoJSON latitude increases northward; OpenGL clip-space Y increases upward.
    clipPosition = clipPosition * uCameraZoom + uCameraPan;
    clipPosition.y += aElevation * uElevationScale;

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

[[nodiscard]] GLuint CompileShader(
    const GLenum type,
    const char* source) noexcept {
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
    viewport_aspect_location_ = glGetUniformLocation(program_, "uViewportAspect");
    map_aspect_location_ = glGetUniformLocation(program_, "uMapAspect");
    elevation_scale_location_ = glGetUniformLocation(program_, "uElevationScale");
    boundary_factor_location_ = glGetUniformLocation(program_, "uBoundaryFactor");
    camera_zoom_location_ = glGetUniformLocation(program_, "uCameraZoom");
    camera_pan_location_ = glGetUniformLocation(program_, "uCameraPan");

    return map_min_location_ >= 0 && map_size_location_ >= 0 &&
           viewport_aspect_location_ >= 0 && map_aspect_location_ >= 0 &&
           elevation_scale_location_ >= 0 && boundary_factor_location_ >= 0 &&
           camera_zoom_location_ >= 0 && camera_pan_location_ >= 0;
}

void NativeMapRenderer::DestroyProgram() noexcept {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

bool NativeMapRenderer::Initialize(
    const strategos::map::MapRenderMesh& mesh) {
    Shutdown();

    if (mesh.fill_vertices.empty() || mesh.fill_indices.empty() ||
        mesh.fill_vertices.size() >
            static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.fill_indices.size() >
            static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.boundary_vertices.size() >
            static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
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
    glGenBuffers(1, &boundary_buffer_);

    if (vertex_array_ == 0 || fill_buffer_ == 0 ||
        index_buffer_ == 0 || boundary_buffer_ == 0) {
        Shutdown();
        return false;
    }

    glBindVertexArray(vertex_array_);

    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(
            mesh.fill_vertices.size() * sizeof(strategos::map::MapRenderVertex)),
        mesh.fill_vertices.data(),
        GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(mesh.fill_indices.size() * sizeof(std::uint32_t)),
        mesh.fill_indices.data(),
        GL_STATIC_DRAW);

    constexpr GLsizei stride =
        static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(
        1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(
        2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));

    glBindBuffer(GL_ARRAY_BUFFER, boundary_buffer_);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(
            mesh.boundary_vertices.size() * sizeof(strategos::map::MapRenderVertex)),
        mesh.boundary_vertices.data(),
        GL_STATIC_DRAW);

    index_count_ = static_cast<GLsizei>(mesh.fill_indices.size());
    boundary_vertex_count_ = static_cast<GLsizei>(mesh.boundary_vertices.size());

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    ready_ = glGetError() == GL_NO_ERROR;
    if (!ready_) Shutdown();
    return ready_;
}

void NativeMapRenderer::Resize(
    const std::int32_t width,
    const std::int32_t height) noexcept {
    if (width <= 0 || height <= 0) return;
    glViewport(0, 0, width, height);
    viewport_aspect_ = static_cast<float>(width) / static_cast<float>(height);
}

void NativeMapRenderer::SetCamera(
    const float zoom,
    const float pan_x,
    const float pan_y) noexcept {
    camera_zoom_ = std::clamp(zoom, 1.0F, strategos::map::kMaximumCameraZoom);
    camera_pan_x_ = std::clamp(pan_x, -1.0F, 1.0F);
    camera_pan_y_ = std::clamp(pan_y, -1.0F, 1.0F);
}

void NativeMapRenderer::Draw() noexcept {
    if (!ready_) return;

    glClearColor(0.035F, 0.075F, 0.105F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(program_);
    glUniform2f(map_min_location_, map_min_x_, map_min_y_);
    glUniform2f(map_size_location_, map_size_x_, map_size_y_);
    glUniform1f(viewport_aspect_location_, viewport_aspect_);
    glUniform1f(map_aspect_location_, map_size_x_ / map_size_y_);
    glUniform1f(elevation_scale_location_, 0.006F);
    glUniform1f(camera_zoom_location_, camera_zoom_);
    const auto pan_limits = strategos::map::ComputeCameraPanLimits(
        map_size_x_ / map_size_y_, viewport_aspect_, camera_zoom_);
    glUniform2f(camera_pan_location_,
        strategos::map::CameraPanFractionToClip(camera_pan_x_, pan_limits.x),
        strategos::map::CameraPanFractionToClip(camera_pan_y_, pan_limits.y));

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vertex_array_);

    constexpr GLsizei stride =
        static_cast<GLsizei>(sizeof(strategos::map::MapRenderVertex));
    glBindBuffer(GL_ARRAY_BUFFER, fill_buffer_);
    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
    glVertexAttribPointer(
        1, 1, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
    glVertexAttribPointer(
        2, 4, GL_FLOAT, GL_FALSE, stride,
        reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));

    glUniform1f(boundary_factor_location_, 1.0F);
    glDrawElements(GL_TRIANGLES, index_count_, GL_UNSIGNED_INT, nullptr);

    if (boundary_vertex_count_ > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, boundary_buffer_);
        glVertexAttribPointer(
            0, 2, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, x)));
        glVertexAttribPointer(
            1, 1, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, elevation)));
        glVertexAttribPointer(
            2, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(strategos::map::MapRenderVertex, red)));
        glUniform1f(boundary_factor_location_, 0.38F);
        glDrawArrays(GL_LINES, 0, boundary_vertex_count_);
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
}

void NativeMapRenderer::AbandonContext() noexcept {
    ready_ = false;
    program_ = 0;
    vertex_array_ = 0;
    fill_buffer_ = 0;
    index_buffer_ = 0;
    boundary_buffer_ = 0;
    index_count_ = 0;
    boundary_vertex_count_ = 0;
}

void NativeMapRenderer::Shutdown() noexcept {
    ready_ = false;
    const bool context_available = glGetString(GL_VERSION) != nullptr;
    if (!context_available) {
        boundary_buffer_ = 0;
        index_buffer_ = 0;
        fill_buffer_ = 0;
        vertex_array_ = 0;
        program_ = 0;
        index_count_ = 0;
        boundary_vertex_count_ = 0;
        return;
    }
    if (boundary_buffer_ != 0) {
        glDeleteBuffers(1, &boundary_buffer_);
        boundary_buffer_ = 0;
    }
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
    boundary_vertex_count_ = 0;
}

}  // namespace strategos::android
