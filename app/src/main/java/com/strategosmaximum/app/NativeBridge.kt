package com.strategosmaximum.app

internal object NativeBridge {
    init { System.loadLibrary("strategos_engine") }
    external fun engineVersion(): String
    external fun nativeCreate(mapData: ByteArray): Long
    external fun nativeCreateStgMap02Index(manifestData: ByteArray): Long
    external fun nativeSelectVisibleChunks(
        handle: Long, viewportAspect: Float, zoom: Float,
        panX: Float, panY: Float, lod: Int
    ): IntArray
    external fun nativeDestroyStgMap02Index(handle: Long)
    external fun nativeAbandonContext(handle: Long)
    external fun nativeResize(handle: Long, width: Int, height: Int)
    external fun nativeSetCamera(handle: Long, zoom: Float, panX: Float, panY: Float)
    external fun nativeGetCameraPanLimits(handle: Long, zoom: Float): FloatArray
    external fun nativeHitTest(handle: Long, pixelX: Float, pixelY: Float): Int
    external fun nativeSetSelectedProvince(handle: Long, provinceId: Int)
    external fun nativeDraw(handle: Long)
    external fun nativeDestroy(handle: Long)
}
