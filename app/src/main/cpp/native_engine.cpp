#include "map_renderer.hpp"

#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_mesh_builder.hpp"
#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgmap02_chunk_selector.hpp"
#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_chunk_cache.hpp"
#include "strategos/map/map_camera.hpp"

#include <jni.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <vector>
#include <span>
#include <utility>
#include <string>

namespace {
constexpr char kEngineVersion[] = "Strategos Maximum native core v0.4.0";

struct StgMap02RuntimeIndex final {
    strategos::map::StgMap02Manifest manifest;
    strategos::map::StgMap02ChunkSelector selector;
    strategos::map::StgMap02ChunkCache cache{32U * 1024U * 1024U};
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

extern "C" JNIEXPORT jboolean JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDrawStgMap02(
    JNIEnv* env, jobject, jlong renderer_handle, jlong index_handle,
    jintArray visible_chunk_indices) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(renderer_handle);
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(index_handle);
    if (renderer == nullptr || runtime == nullptr || visible_chunk_indices == nullptr) {
        return JNI_FALSE;
    }
    const jsize count = env->GetArrayLength(visible_chunk_indices);
    if (count <= 0) return JNI_FALSE;
    std::vector<jint> raw_indices(static_cast<std::size_t>(count));
    env->GetIntArrayRegion(visible_chunk_indices, 0, count, raw_indices.data());
    if (env->ExceptionCheck()) return JNI_FALSE;
    std::vector<std::uint32_t> indices;
    indices.reserve(raw_indices.size());
    for (const jint value : raw_indices) {
        if (value >= 0 && static_cast<std::size_t>(value) < runtime->manifest.chunks.size()) {
            indices.push_back(static_cast<std::uint32_t>(value));
        }
    }
    return renderer->DrawStgMap02(runtime->manifest, runtime->cache, indices)
        ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeHitTestStgMap02(
    JNIEnv* env,jobject,jlong renderer_handle,jlong index_handle,jfloat px,jfloat py,jintArray visible_array) {
    auto* renderer=reinterpret_cast<strategos::android::NativeMapRenderer*>(renderer_handle);
    auto* runtime=reinterpret_cast<StgMap02RuntimeIndex*>(index_handle);
    if(!renderer || !runtime || !visible_array) return -1;
    const jsize count=env->GetArrayLength(visible_array); if(count<=0) return -1;
    std::vector<jint> raw(static_cast<std::size_t>(count));
    env->GetIntArrayRegion(visible_array,0,count,raw.data());
    if(env->ExceptionCheck()) return -1;
    std::vector<std::uint32_t> ids; ids.reserve(raw.size());
    for(jint v:raw) if(v>=0 && static_cast<std::size_t>(v)<runtime->manifest.chunks.size()) ids.push_back(static_cast<std::uint32_t>(v));
    return renderer->HitTestStgMap02Screen(px,py,runtime->manifest,runtime->cache,ids);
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

extern "C" JNIEXPORT jlong JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeCreateStgMap02Renderer(JNIEnv*,jobject,jlong index_handle) {
    auto* runtime=reinterpret_cast<StgMap02RuntimeIndex*>(index_handle);if(runtime==nullptr)return 0;
    auto renderer=std::make_unique<strategos::android::NativeMapRenderer>();
    if(!renderer->InitializeStgMap02(runtime->manifest))return 0;
    return reinterpret_cast<jlong>(renderer.release());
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

extern "C" JNIEXPORT jstring JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeGetStgMap02ChunkPath(
    JNIEnv* env, jobject, jlong handle, jint chunk_index) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr || chunk_index < 0 ||
        static_cast<std::size_t>(chunk_index) >= runtime->manifest.chunks.size()) {
        return nullptr;
    }
    const auto& path = runtime->manifest.chunks[static_cast<std::size_t>(chunk_index)].path;
    return env->NewStringUTF(path.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeCacheStgMap02Chunk(
    JNIEnv* env, jobject, jlong handle, jint chunk_index, jbyteArray chunk_data) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr || chunk_data == nullptr || chunk_index < 0 ||
        static_cast<std::size_t>(chunk_index) >= runtime->manifest.chunks.size()) {
        return JNI_FALSE;
    }
    const jsize byte_count = env->GetArrayLength(chunk_data);
    if (byte_count <= 0) return JNI_FALSE;
    const auto expected = runtime->manifest.chunks[static_cast<std::size_t>(chunk_index)].encoded_bytes;
    if (static_cast<std::uint32_t>(byte_count) != expected) return JNI_FALSE;
    jbyte* raw_bytes = env->GetByteArrayElements(chunk_data, nullptr);
    if (raw_bytes == nullptr) return JNI_FALSE;
    strategos::map::StgMap02ChunkData decoded;
    const auto bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw_bytes),
        static_cast<std::size_t>(byte_count));
    const auto result = strategos::map::StgMap02ChunkReader::Read(
        bytes, runtime->manifest, static_cast<std::uint32_t>(chunk_index), decoded);
    env->ReleaseByteArrayElements(chunk_data, raw_bytes, JNI_ABORT);
    if (!result.ok()) return JNI_FALSE;
    return runtime->cache.Insert(static_cast<std::uint32_t>(chunk_index), std::move(decoded))
        ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeStgMap02CachedChunkCount(
    JNIEnv*, jobject, jlong handle) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    return runtime == nullptr ? 0 : static_cast<jint>(runtime->cache.size());
}

extern "C" JNIEXPORT jlongArray JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeGetStgMap02CacheStats(
    JNIEnv* env, jobject, jlong handle) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr) return env->NewLongArray(0);
    const auto stats = runtime->cache.GetStats();
    const jlong values[] = {
        static_cast<jlong>(stats.entries),
        static_cast<jlong>(stats.resident_bytes),
        static_cast<jlong>(stats.budget_bytes),
        static_cast<jlong>(stats.hits),
        static_cast<jlong>(stats.misses),
        static_cast<jlong>(stats.evictions),
        static_cast<jlong>(stats.peak_resident_bytes)
    };
    jlongArray result = env->NewLongArray(7);
    if (result != nullptr) env->SetLongArrayRegion(result, 0, 7, values);
    return result;
}
