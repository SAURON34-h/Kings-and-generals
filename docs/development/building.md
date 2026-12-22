# Building and Testing

## Android application

Open the repository in Android Studio. Use JDK 17, Android SDK 35, Android NDK and CMake 3.22.1. Allow Gradle to sync and install any missing SDK/NDK components through Android Studio.

The Android module currently targets:

- Minimum Android API: 23
- Target Android API: 35
- ABIs: armeabi-v7a and arm64-v8a
- Native language: C++20
- Rendering: OpenGL ES 3.0

The renderer requires an Android device with OpenGL ES 3.0 support.

## Native core tests

The C++ core tests can be built without Android Studio or the Android NDK. Python 3 is required for the test-only map asset fixture; CTest invokes the offline compiler and then loads the generated asset through the native C++ reader and mesh builder:

```sh
cmake -S engine -B build/native -DSTRATEGOS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --parallel 2
ctest --test-dir build/native --output-on-failure
```

The GitHub Actions workflow runs the native tests on foundation, map and renderer branches and on pull requests targeting main.

## Build status

Native core tests run on GitHub Actions. The Android APK has not yet been built or tested on a physical device. Performance has not yet been measured on representative Android hardware.
