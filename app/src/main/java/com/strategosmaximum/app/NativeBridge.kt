package com.strategosmaximum.app

/**
 * Narrow JNI boundary between the Android application and native engine.
 *
 * Simulation logic must remain in the native engine, not in this bridge.
 */
internal object NativeBridge {
    init {
        System.loadLibrary("strategos_engine")
    }

    external fun engineVersion(): String
}
