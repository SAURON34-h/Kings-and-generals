package com.strategosmaximum.app

import org.junit.Assert.assertEquals
import org.junit.Test

class ChunkFailureVisibilityPolicyTest {
    @Test
    fun manualRetrySelectsOnlyVisibleQuarantinedChunks() {
        val failed = setOf(2, 7, 11, 19)
        val visible = intArrayOf(1, 2, 5, 11)
        assertEquals(setOf(2, 11), ChunkFailureVisibilityPolicy.visibleFailures(failed, visible))
    }

    @Test
    fun offscreenFailuresRemainQuarantined() {
        val failed = setOf(4, 8, 12)
        val visible = intArrayOf(4, 5)
        val retried = ChunkFailureVisibilityPolicy.visibleFailures(failed, visible)
        assertEquals(setOf(8, 12), failed - retried)
    }

    @Test
    fun emptyVisibleViewportDoesNotClearAnyFailure() {
        val failed = setOf(3, 6)
        assertEquals(emptySet<Int>(), ChunkFailureVisibilityPolicy.visibleFailures(failed, intArrayOf()))
        assertEquals(failed, failed - ChunkFailureVisibilityPolicy.visibleFailures(failed, intArrayOf()))
    }
}
