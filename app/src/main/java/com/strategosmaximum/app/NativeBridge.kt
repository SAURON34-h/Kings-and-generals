package com.strategosmaximum.app

/**
 * Narrow JNI boundary between Android presentation and native engine.
 * Calls that touch OpenGL must run on the GLSurfaceView render thread.
 */
internal object NativeBridge {
    init {
        System.loadLibrary("strategos_engine")
    }

    external fun engineVersion(): String
    external fun nativeCreate(): Long
    external fun nativeAbandonContext(handle: Long)
    external fun nativeResize(handle: Long, width: Int, height: Int)
    external fun nativeSetCamera(handle: Long, zoom: Float, panX: Float, panY: Float)
    external fun nativeDraw(handle: Long)
    external fun nativeDestroy(handle: Long)
}
