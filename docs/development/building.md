# Building and Testing

## Android application

Open the repository in Android Studio. Use JDK 17, Android SDK 35, Android NDK and CMake 3.22.1. Allow Gradle to sync and install any missing SDK/NDK components through Android Studio.

The Android module currently targets:

- Minimum Android API: 23
- Target Android API: 35
- ABIs: armeabi-v7a and arm64-v8a
- Native language: C++20

## Native core tests

The map core can be tested on a desktop host with CMake 3.22.1 or newer:

```sh
cmake -S engine -B build/native -DSTRATEGOS_BUILD_TESTS=ON
cmake --build build/native --config Release
ctest --test-dir build/native --output-on-failure
```

The native tests do not require Android SDK or NDK.

## Build status

The source files in this release have not yet been built in Android Studio or tested on physical Android hardware. Run the host tests and Android build before treating the release as verified.
