package com.strategosmaximum.app

import android.content.res.AssetManager

internal object NativeBridge {
    init { System.loadLibrary("strategos_engine") }
    external fun engineVersion(): String
    external fun nativePreflightStgLayerPackage(
        assets: AssetManager, catalogData: ByteArray, assetRoot: String
    ): IntArray
    external fun nativeCreateStgMap02Index(manifestData: ByteArray): Long
    external fun nativeCreateStgMap02Renderer(indexHandle: Long): Long
    external fun nativeSelectVisibleChunks(
        handle: Long, viewportAspect: Float, zoom: Float,
        panX: Float, panY: Float, lod: Int
    ): IntArray
    external fun nativeGetStgMap02ChunkPath(handle: Long, chunkIndex: Int): String?
    external fun nativeCacheStgMap02Chunk(handle: Long, chunkIndex: Int, bytes: ByteArray): Boolean
    external fun nativeStgMap02CachedChunkCount(handle: Long): Int
    external fun nativeIsStgMap02ChunkCached(handle: Long, chunkIndex: Int): Boolean
    external fun nativeGetStgMap02ChunkTotalCount(handle: Long): Int
    // [entries, residentBytes, budgetBytes, hits, misses, evictions, peakResidentBytes]
    external fun nativeGetStgMap02CacheStats(handle: Long): LongArray
    external fun nativeDestroyStgMap02Index(handle: Long)
    external fun nativeAbandonContext(handle: Long)
    external fun nativeResize(handle: Long, width: Int, height: Int)
    external fun nativeSetCamera(handle: Long, zoom: Float, panX: Float, panY: Float)
    external fun nativeGetCameraPanLimits(handle: Long, zoom: Float): FloatArray
    external fun nativeGetVisibleProvinceBounds(
        rendererHandle: Long, indexHandle: Long, visibleChunkIndices: IntArray
    ): IntArray
    external fun nativeHitTestStgMap02(
        rendererHandle: Long, indexHandle: Long, pixelX: Float, pixelY: Float,
        visibleChunkIndices: IntArray
    ): Int
    external fun nativeSetSelectedProvince(handle: Long, provinceId: Int)
    external fun nativeDrawStgMap02(rendererHandle: Long, indexHandle: Long, visibleChunkIndices: IntArray): Boolean
    external fun nativeDestroy(handle: Long)
}
