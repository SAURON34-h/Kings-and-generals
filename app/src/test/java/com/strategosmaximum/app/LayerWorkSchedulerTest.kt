package com.strategosmaximum.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class LayerWorkSchedulerTest {
    @Test
    fun roundRobinPreventsProvinceQueueFromStarvingOtherLayers() {
        val scheduler = LayerWorkScheduler(maximumPending = 16, maximumPendingPerLayer = 8)
        repeat(3) { index ->
            assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, index) {})
        }
        repeat(2) { index ->
            assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.TOPOLOGY, index) {})
        }

        val order = buildList {
            repeat(5) { add(scheduler.pollNext()!!.layer) }
        }
        assertEquals(
            listOf(
                LayerWorkScheduler.Layer.PROVINCE,
                LayerWorkScheduler.Layer.TOPOLOGY,
                LayerWorkScheduler.Layer.PROVINCE,
                LayerWorkScheduler.Layer.TOPOLOGY,
                LayerWorkScheduler.Layer.PROVINCE
            ),
            order
        )
    }

    @Test
    fun enforcesGlobalAndPerLayerPendingQuotas() {
        val scheduler = LayerWorkScheduler(maximumPending = 3, maximumPendingPerLayer = 2)
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 1) {})
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 2) {})
        assertFalse(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 3) {})
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.TOPOLOGY, 1) {})
        assertFalse(scheduler.enqueue(LayerWorkScheduler.Layer.ELEVATION, 1) {})
        assertEquals(3, scheduler.pendingCount())
        assertEquals(3, scheduler.queuedCount())
    }

    @Test
    fun deduplicatesQueuedAndInFlightKeysUntilCompletion() {
        val scheduler = LayerWorkScheduler()
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 9) {})
        val active = scheduler.pollNext()!!
        assertFalse(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 9) {})
        scheduler.complete(active)
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 9) {})
    }

    @Test
    fun completingFailedWorkReleasesQuotaAndLeavesOtherLayersRunnable() {
        val scheduler = LayerWorkScheduler(maximumPending = 1, maximumPendingPerLayer = 1)
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.PROVINCE, 4) {
            throw IllegalStateException("test failure")
        })
        val failed = scheduler.pollNext()!!
        try {
            failed.action()
        } catch (_: IllegalStateException) {
            // The runtime dispatcher catches task failures and always calls complete().
        } finally {
            scheduler.complete(failed)
        }
        assertTrue(scheduler.enqueue(LayerWorkScheduler.Layer.TOPOLOGY, 4) {})
        assertEquals(LayerWorkScheduler.Layer.TOPOLOGY, scheduler.pollNext()!!.layer)
        assertNull(scheduler.pollNext())
    }
}
