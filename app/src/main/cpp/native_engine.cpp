#include "map_renderer.hpp"

#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_mesh_builder.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgmap02_chunk_selector.hpp"
#include "strategos/map/map_camera.hpp"

#include <jni.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <vector>
#include <span>
#include <utility>

namespace {
constexpr char kEngineVersion[] = "Strategos Maximum native core v0.4.0";

struct StgMap02RuntimeIndex final {
    strategos::map::StgMap02Manifest manifest;
    strategos::map::StgMap02ChunkSelector selector;
};
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_strategosmaximum_app_NativeBridge_engineVersion(JNIEnv* env, jobject) {
    return env->NewStringUTF(kEngineVersion);
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeCreate(
    JNIEnv* env, jobject, const jbyteArray map_data) {
    if (map_data == nullptr) return 0;
    const jsize byte_count = env->GetArrayLength(map_data);
    if (byte_count <= 0) return 0;
    jbyte* raw_bytes = env->GetByteArrayElements(map_data, nullptr);
    if (raw_bytes == nullptr) return 0;

    strategos::map::MapDataset dataset;
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw_bytes),
        static_cast<std::size_t>(byte_count));
    const auto loaded = strategos::map::MapBinaryReader::Load(bytes, dataset);
    env->ReleaseByteArrayElements(map_data, raw_bytes, JNI_ABORT);
    if (!loaded.ok()) return 0;

    strategos::map::MapRenderMesh mesh;
    if (!strategos::map::MapMeshBuilder::Build(dataset, mesh).ok()) return 0;
    auto renderer = std::make_unique<strategos::android::NativeMapRenderer>();
    if (!renderer->Initialize(std::move(dataset), mesh)) return 0;
    return reinterpret_cast<jlong>(renderer.release());
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeAbandonContext(JNIEnv*, jobject, jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) renderer->AbandonContext();
}
extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeResize(JNIEnv*, jobject, jlong handle, jint width, jint height) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) renderer->Resize(width, height);
}
extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeSetCamera(JNIEnv*, jobject, jlong handle, jfloat zoom, jfloat pan_x, jfloat pan_y) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) renderer->SetCamera(zoom, pan_x, pan_y);
}
extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeSetSelectedProvince(
    JNIEnv*, jobject, jlong handle, jint province_id) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) renderer->SetSelectedProvince(province_id);
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDraw(JNIEnv*, jobject, jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) renderer->Draw();
}
extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDestroy(JNIEnv*, jobject, jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    delete renderer;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeGetCameraPanLimits(
    JNIEnv* env, jobject, jlong handle, jfloat zoom) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    const auto limits = renderer != nullptr
        ? renderer->GetCameraPanLimits(zoom)
        : strategos::map::CameraPanLimits{};
    const jfloat values[] = {limits.x, limits.y};
    jfloatArray result = env->NewFloatArray(2);
    if (result != nullptr) env->SetFloatArrayRegion(result, 0, 2, values);
    return result;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeHitTest(
    JNIEnv*, jobject, jlong handle, jfloat pixel_x, jfloat pixel_y) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    return renderer != nullptr ? renderer->HitTestScreen(pixel_x, pixel_y) : -1;
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeCreateStgMap02Index(
    JNIEnv* env, jobject, const jbyteArray manifest_data) {
    if (manifest_data == nullptr) return 0;
    const jsize byte_count = env->GetArrayLength(manifest_data);
    if (byte_count <= 0) return 0;
    jbyte* raw_bytes = env->GetByteArrayElements(manifest_data, nullptr);
    if (raw_bytes == nullptr) return 0;
    auto runtime = std::make_unique<StgMap02RuntimeIndex>();
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw_bytes),
        static_cast<std::size_t>(byte_count));
    const auto loaded = strategos::map::StgMap02ManifestReader::Read(
        bytes, runtime->manifest);
    env->ReleaseByteArrayElements(manifest_data, raw_bytes, JNI_ABORT);
    if (!loaded.ok() || !runtime->selector.Build(runtime->manifest)) return 0;
    return reinterpret_cast<jlong>(runtime.release());
}

extern "C" JNIEXPORT jintArray JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeSelectVisibleChunks(
    JNIEnv* env, jobject, jlong handle, jfloat viewport_aspect,
    jfloat zoom, jfloat pan_x, jfloat pan_y, jint lod) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr || lod < 0 || lod > 2) return env->NewIntArray(0);
    strategos::map::MapWorldBounds bounds;
    const auto& manifest = runtime->manifest;
    if (!strategos::map::ComputeCameraVisibleBounds(
            manifest.world_min_x, manifest.world_min_y,
            manifest.world_max_x, manifest.world_max_y,
            viewport_aspect, zoom, pan_x, pan_y, bounds)) {
        return env->NewIntArray(0);
    }
    std::vector<std::uint32_t> selected;
    if (!runtime->selector.SelectVisibleChunks(
            bounds, static_cast<std::uint8_t>(lod), selected, true) ||
        selected.size() > static_cast<std::size_t>(std::numeric_limits<jsize>::max())) {
        return env->NewIntArray(0);
    }
    const jsize count = static_cast<jsize>(selected.size());
    jintArray result = env->NewIntArray(count);
    if (result == nullptr || count == 0) return result;
    std::vector<jint> indices;
    indices.reserve(selected.size());
    for (const auto index : selected) indices.push_back(static_cast<jint>(index));
    env->SetIntArrayRegion(result, 0, count, indices.data());
    return result;
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDestroyStgMap02Index(
    JNIEnv*, jobject, jlong handle) {
    delete reinterpret_cast<StgMap02RuntimeIndex*>(handle);
}
