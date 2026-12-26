#include "map_renderer.hpp"
#include "android_asset_layer_payload_source.hpp"

#include "strategos/map/layer_package_preflight.hpp"
#include "strategos/map/map_layer_catalog_reader.hpp"

#include "strategos/map/stgmap02_manifest_reader.hpp"
#include "strategos/map/stgmap02_chunk_selector.hpp"
#include "strategos/map/stgmap02_chunk_reader.hpp"
#include "strategos/map/stgmap02_chunk_cache.hpp"
#include "strategos/map/map_camera.hpp"

#include <jni.h>
#include <android/asset_manager_jni.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <vector>
#include <span>
#include <utility>
#include <string>
#include <array>
#include <exception>

namespace {
constexpr char kEngineVersion[] = "Strategos Maximum native core v0.4.0";

struct StgMap02RuntimeIndex final {
    strategos::map::StgMap02Manifest manifest;
    strategos::map::StgMap02ChunkSelector selector;
    strategos::map::StgMap02ChunkCache cache{32U * 1024U * 1024U};
};
}


extern "C" JNIEXPORT jintArray JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativePreflightStgLayerPackage(
    JNIEnv* env, jobject, jobject java_assets, jbyteArray catalog_data, jstring java_asset_root) {
    constexpr jsize kResultLength = 4 + static_cast<jsize>(strategos::map::kMapLayerCount) * 5;
    const auto make_result = [env](const std::array<jint, 4 + strategos::map::kMapLayerCount * 5>& values) {
        jintArray result = env->NewIntArray(static_cast<jsize>(values.size()));
        if (result != nullptr) {
            env->SetIntArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
        }
        return result;
    };
    std::array<jint, 4 + strategos::map::kMapLayerCount * 5> values{};
    values[0] = -1; // Catalog reader result; -1 means JNI input validation failed.
    values[1] = static_cast<jint>(strategos::map::LayerPackagePreflightCode::kInvalidCatalog);
    if (java_assets == nullptr || catalog_data == nullptr || java_asset_root == nullptr) {
        return make_result(values);
    }
    const jsize catalog_size = env->GetArrayLength(catalog_data);
    if (catalog_size <= 0 || static_cast<std::size_t>(catalog_size) >
            strategos::map::kStgLayerCatalogMaximumBytes) {
        return make_result(values);
    }
    const char* root_chars = env->GetStringUTFChars(java_asset_root, nullptr);
    if (root_chars == nullptr) {
        return make_result(values);
    }
    std::string asset_root;
    try {
        asset_root.assign(root_chars);
    } catch (...) {
        env->ReleaseStringUTFChars(java_asset_root, root_chars);
        return make_result(values);
    }
    env->ReleaseStringUTFChars(java_asset_root, root_chars);
    if (!strategos::map::IsSafeLayerRelativePath(asset_root)) {
        return make_result(values);
    }
    jbyte* raw_catalog = env->GetByteArrayElements(catalog_data, nullptr);
    if (raw_catalog == nullptr) {
        return make_result(values);
    }
    strategos::map::StgLayerCatalog catalog;
    const std::array<strategos::map::MapLayerDataFormatSupport, 1> supported_formats{{
        {strategos::map::MapLayerKind::Province, 2U, 0U}
    }};
    const auto catalog_bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(raw_catalog), static_cast<std::size_t>(catalog_size));
    strategos::map::StgLayerCatalogResult catalog_result;
    try {
        catalog_result = strategos::map::StgLayerCatalogReader::Read(
            catalog_bytes, supported_formats, catalog);
    } catch (...) {
        env->ReleaseByteArrayElements(catalog_data, raw_catalog, JNI_ABORT);
        return make_result(values);
    }
    env->ReleaseByteArrayElements(catalog_data, raw_catalog, JNI_ABORT);
    values[0] = static_cast<jint>(catalog_result.code);
    values[3] = static_cast<jint>(catalog_result.element_index);
    if (!catalog_result.ok()) {
        return make_result(values);
    }
    AAssetManager* manager = AAssetManager_fromJava(env, java_assets);
    if (manager == nullptr) {
        return make_result(values);
    }
    const std::array<strategos::map::LayerPayloadLimit, 1> limits{{
        {strategos::map::MapLayerKind::Province, 8U * 1024U * 1024U}
    }};
    try {
        strategos::android::AndroidAssetLayerPayloadSource source(manager, std::move(asset_root));
        const auto preflight = strategos::map::PreflightLayerPackage(catalog, limits, source);
        values[1] = static_cast<jint>(preflight.code);
        values[2] = static_cast<jint>(preflight.layer_count);
        for (std::size_t i = 0; i < preflight.layer_count && i < strategos::map::kMapLayerCount; ++i) {
            const std::size_t offset = 4U + i * 5U;
            values[offset] = static_cast<jint>(preflight.layers[i].kind);
            values[offset + 1U] = static_cast<jint>(preflight.layers[i].status);
            values[offset + 2U] = static_cast<jint>(preflight.layers[i].verification_code);
            const std::uint64_t bytes = preflight.layers[i].bytes_verified;
            values[offset + 3U] = static_cast<jint>(static_cast<std::uint32_t>(bytes));
            values[offset + 4U] = static_cast<jint>(static_cast<std::uint32_t>(bytes >> 32U));
        }
    } catch (...) {
        values[1] = static_cast<jint>(strategos::map::LayerPackagePreflightCode::kInvalidCatalog);
    }
    (void)kResultLength;
    return make_result(values);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_strategosmaximum_app_NativeBridge_engineVersion(JNIEnv* env, jobject) {
    return env->NewStringUTF(kEngineVersion);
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

// Draws only the active STGMAP02 runtime chunks.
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


extern "C" JNIEXPORT jintArray JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeGetVisibleProvinceBounds(
    JNIEnv* env, jobject, jlong renderer_handle, jlong index_handle, jintArray visible_array) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(renderer_handle);
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(index_handle);
    if (renderer == nullptr || runtime == nullptr || visible_array == nullptr) return env->NewIntArray(0);
    const jsize count = env->GetArrayLength(visible_array);
    if (count <= 0) return env->NewIntArray(0);
    std::vector<jint> raw(static_cast<std::size_t>(count));
    env->GetIntArrayRegion(visible_array, 0, count, raw.data());
    if (env->ExceptionCheck()) return env->NewIntArray(0);
    std::vector<std::uint32_t> ids;
    ids.reserve(raw.size());
    for (const jint value : raw)
        if (value >= 0 && static_cast<std::size_t>(value) < runtime->manifest.chunks.size())
            ids.push_back(static_cast<std::uint32_t>(value));
    const auto bounds = renderer->VisibleProvinceScreenBounds(runtime->manifest, runtime->cache, ids);
    if (bounds.size() > static_cast<std::size_t>(std::numeric_limits<jsize>::max()))
        return env->NewIntArray(0);
    const jsize size = static_cast<jsize>(bounds.size());
    jintArray result = env->NewIntArray(size);
    if (result != nullptr && size > 0) env->SetIntArrayRegion(result, 0, size, bounds.data());
    return result;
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

extern "C" JNIEXPORT jboolean JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeIsStgMap02ChunkCached(
    JNIEnv*, jobject, jlong handle, jint chunk_index) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr || chunk_index < 0 ||
        static_cast<std::size_t>(chunk_index) >= runtime->manifest.chunks.size()) {
        return JNI_FALSE;
    }
    return runtime->cache.Contains(static_cast<std::uint32_t>(chunk_index))
        ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeGetStgMap02ChunkTotalCount(
    JNIEnv*, jobject, jlong handle) {
    auto* runtime = reinterpret_cast<StgMap02RuntimeIndex*>(handle);
    if (runtime == nullptr ||
        runtime->manifest.chunks.size() > static_cast<std::size_t>(std::numeric_limits<jint>::max())) {
        return 0;
    }
    return static_cast<jint>(runtime->manifest.chunks.size());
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
