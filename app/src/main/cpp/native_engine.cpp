#include "map_renderer.hpp"

#include "strategos/map/map_dataset.hpp"
#include "strategos/map/map_mesh_builder.hpp"

#include <jni.h>

#include <array>
#include <cstdint>
#include <memory>

namespace {

constexpr char kEngineVersion[] = "Strategos Maximum native core v0.3.0";

[[nodiscard]] bool BuildDemoMesh(strategos::map::MapRenderMesh& mesh) {
    using namespace strategos::map;

    constexpr std::array<ProvinceRecord, 3> provinces{{
        {0, 1, 0, 1, 1, 0},
        {1, 1, 1, 2, 2, 0},
        {2, 2, 3, 1, 1, 0}
    }};
    constexpr std::array<ProvinceId, 4> adjacency{{1, 0, 2, 1}};
    constexpr std::array<TerrainDefinition, 2> terrains{{
        {1, 100, 0, 0, 0x567D58FFU},
        {2, 135, 3, 0, 0x8C8766FFU}
    }};
    constexpr std::array<ProvinceShape, 3> shapes{{
        {0, 0, 1, 0},
        {1, 1, 1, 0},
        {2, 2, 1, 0}
    }};
    constexpr std::array<PolygonRing, 3> rings{{
        {0, 4, 0},
        {4, 4, 0},
        {8, 4, 0}
    }};
    constexpr std::array<MapPoint, 12> vertices{{
        {0.0F, 0.0F}, {1.0F, 0.1F}, {1.0F, 1.1F}, {0.0F, 1.0F},
        {1.0F, 0.1F}, {2.0F, 0.0F}, {2.1F, 1.0F}, {1.0F, 1.1F},
        {2.0F, 0.0F}, {3.0F, 0.2F}, {3.0F, 1.2F}, {2.1F, 1.0F}
    }};

    MapDataset dataset;
    const auto loaded = dataset.Load(
        provinces, adjacency, terrains, shapes, rings, vertices);
    if (!loaded.ok()) return false;

    return MapMeshBuilder::Build(dataset, mesh).ok();
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_strategosmaximum_app_NativeBridge_engineVersion(
    JNIEnv* environment,
    jobject /* receiver */) {
    return environment->NewStringUTF(kEngineVersion);
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeCreate(
    JNIEnv* /* environment */,
    jobject /* receiver */) {
    strategos::map::MapRenderMesh mesh;
    if (!BuildDemoMesh(mesh)) return 0;

    auto renderer = std::make_unique<strategos::android::NativeMapRenderer>();
    if (!renderer->Initialize(mesh)) return 0;
    return reinterpret_cast<jlong>(renderer.release());
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeAbandonContext(
    JNIEnv* /* environment */,
    jobject /* receiver */,
    const jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) {
        renderer->AbandonContext();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeResize(
    JNIEnv* /* environment */,
    jobject /* receiver */,
    const jlong handle,
    const jint width,
    const jint height) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) {
        renderer->Resize(width, height);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeSetCamera(
    JNIEnv* /* environment */,
    jobject /* receiver */,
    const jlong handle,
    const jfloat zoom,
    const jfloat pan_x,
    const jfloat pan_y) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) {
        renderer->SetCamera(zoom, pan_x, pan_y);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDraw(
    JNIEnv* /* environment */,
    jobject /* receiver */,
    const jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    if (renderer != nullptr) {
        renderer->Draw();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_strategosmaximum_app_NativeBridge_nativeDestroy(
    JNIEnv* /* environment */,
    jobject /* receiver */,
    const jlong handle) {
    auto* renderer = reinterpret_cast<strategos::android::NativeMapRenderer*>(handle);
    delete renderer;
}
