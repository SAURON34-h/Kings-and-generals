package com.strategosmaximum.app

/** Selects only quarantined chunk IDs that are in the current viewport. */
internal object ChunkFailureVisibilityPolicy {
    fun visibleFailures(failedChunkIds: Set<Int>, visibleChunkIds: IntArray): Set<Int> =
        visibleChunkIds.filterTo(linkedSetOf()) { it in failedChunkIds }
}
