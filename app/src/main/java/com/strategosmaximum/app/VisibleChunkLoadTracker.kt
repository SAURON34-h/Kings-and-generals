package com.strategosmaximum.app

/**
 * Tracks chunks already fetched during one uninterrupted visibility interval.
 *
 * If the viewport needs more detail geometry than the native byte-bounded
 * cache can hold, repeatedly requesting every evicted visible chunk creates an
 * endless read/decode/evict cycle. Keep each chunk's first successful load
 * remembered until it leaves the visible set. Overview geometry remains the
 * visual fallback for detail chunks that cannot stay resident simultaneously.
 */
internal class VisibleChunkLoadTracker {
    private val loadedDuringVisibility = HashSet<Int>()

    @Synchronized
    fun retainVisible(visible: Set<Int>) {
        loadedDuringVisibility.retainAll(visible)
    }

    /** Returns true only when a chunk needs a load in this visibility interval. */
    @Synchronized
    fun shouldLoad(chunkIndex: Int, isCached: Boolean): Boolean {
        if (isCached) {
            loadedDuringVisibility.add(chunkIndex)
            return false
        }
        return chunkIndex !in loadedDuringVisibility
    }

    @Synchronized
    fun recordLoaded(chunkIndex: Int) {
        loadedDuringVisibility.add(chunkIndex)
    }
}
