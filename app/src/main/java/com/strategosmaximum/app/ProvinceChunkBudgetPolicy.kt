package com.strategosmaximum.app

/**
 * Keeps overview coverage underneath progressively streamed detail chunks.
 *
 * The native CPU/GPU caches enforce byte budgets. A fixed count of visible
 * chunks is not a memory budget: chunk payload sizes vary substantially.
 * Overview indices are deliberately first so the renderer paints the fallback
 * before any detailed geometry that has arrived.
 */
internal object ProvinceChunkBudgetPolicy {
    fun selectVisible(primary: IntArray, overview: IntArray): IntArray {
        return (overview.asSequence() + primary.asSequence()).distinct().toList().toIntArray()
    }
}
