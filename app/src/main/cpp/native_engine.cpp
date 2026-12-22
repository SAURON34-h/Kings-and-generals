#include "map_renderer.hpp"

#include "strategos/map/map_binary_reader.hpp"
#include "strategos/map/map_mesh_builder.hpp"

#include <jni.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace {
constexpr char kEngineVersion[] = "Strategos Maximum native core v0.4.0";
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
