package com.strategosmaximum.app

/** Plans visible chunks that are neither resident nor already queued. */
internal object ChunkLoadPlanner {
    fun scheduleCandidates(
        visibleIndices: IntArray,
        isCached: (Int) -> Boolean,
        pending: MutableSet<Int>
    ): List<Int> {
        val result = ArrayList<Int>()
        for (index in visibleIndices) {
            if (index < 0 || isCached(index)) continue
            if (pending.add(index)) result.add(index)
        }
        return result
    }
}
