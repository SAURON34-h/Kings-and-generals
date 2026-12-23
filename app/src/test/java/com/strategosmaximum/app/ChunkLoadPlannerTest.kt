package com.strategosmaximum.app

import org.junit.Assert.assertEquals
import org.junit.Test

class ChunkLoadPlannerTest {
    @Test
    fun repeatedOverlappingPansDoNotReloadResidentChunks() {
        val cached = mutableSetOf<Int>()
        val pending = mutableSetOf<Int>()
        var loads = 0
        fun pan(vararg visible: Int) {
            val candidates = ChunkLoadPlanner.scheduleCandidates(visible, { it in cached }, pending)
            for (chunk in candidates) {
                loads++
                cached.add(chunk)
                pending.remove(chunk)
            }
        }
        pan(1, 2, 3)
        assertEquals(3, loads)
        pan(2, 3, 4)
        assertEquals(4, loads)
        pan(3, 4, 1, 2)
        assertEquals(4, loads)
    }

    @Test
    fun evictedChunkCanBeScheduledAgain() {
        val cached = mutableSetOf(5)
        val pending = mutableSetOf<Int>()
        assertEquals(emptyList<Int>(),
            ChunkLoadPlanner.scheduleCandidates(intArrayOf(5), { it in cached }, pending))
        cached.remove(5)
        assertEquals(listOf(5),
            ChunkLoadPlanner.scheduleCandidates(intArrayOf(5), { it in cached }, pending))
    }

    @Test
    fun pendingChunkIsNotScheduledTwice() {
        val pending = mutableSetOf(7)
        assertEquals(emptyList<Int>(),
            ChunkLoadPlanner.scheduleCandidates(intArrayOf(7, 7), { false }, pending))
    }
}
