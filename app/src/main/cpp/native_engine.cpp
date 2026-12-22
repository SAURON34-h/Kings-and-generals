#include <jni.h>

namespace {

constexpr char kEngineVersion[] = "Strategos Maximum native core v0.1.0";

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_strategosmaximum_app_NativeBridge_engineVersion(
    JNIEnv* environment,
    jobject /* receiver */) {
    return environment->NewStringUTF(kEngineVersion);
}
