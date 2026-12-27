package com.strategosmaximum.app

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class VisibleChunkLoadTrackerTest {
    @Test fun evictedChunkIsNotReloadedWhileItRemainsVisible() {
        val tracker = VisibleChunkLoadTracker()
        val visible = (0 until 96).toSet()
        tracker.retainVisible(visible)

        // Model 96 visible detail chunks competing for a cache that can retain 24.
        repeat(96) { index ->
            assertTrue("first visibility interval should load chunk $index",
                tracker.shouldLoad(index, isCached = false))
            tracker.recordLoaded(index)
        }
        // The first 72 may have been evicted by later insertions, but must not
        // be fetched repeatedly on every camera refresh.
        repeat(20) { pass ->
            for (index in visible) {
                assertFalse("refresh $pass must not reload visible chunk $index",
                    tracker.shouldLoad(index, isCached = false))
            }
        }
    }

    @Test fun overlappingPanPreservesLoadHistoryForChunksStillVisible() {
        val tracker = VisibleChunkLoadTracker()
        val first = (0 until 64).toSet()
        tracker.retainVisible(first)
        first.forEach(tracker::recordLoaded)

        val second = (32 until 96).toSet()
        tracker.retainVisible(second)
        for (index in 32 until 64) {
            assertFalse("overlap chunk $index should not reload", tracker.shouldLoad(index, false))
        }
        for (index in 64 until 96) {
            assertTrue("newly visible chunk $index should load", tracker.shouldLoad(index, false))
            tracker.recordLoaded(index)
        }
    }

    @Test fun leavingAndReenteringViewportAllowsFreshLoad() {
        val tracker = VisibleChunkLoadTracker()
        tracker.retainVisible(setOf(7, 8))
        tracker.recordLoaded(7)
        assertFalse(tracker.shouldLoad(7, isCached = false))

        tracker.retainVisible(setOf(8, 9))
        tracker.retainVisible(setOf(7, 8))
        assertTrue("chunk may be loaded again after leaving visibility", tracker.shouldLoad(7, false))
    }

    @Test fun cacheHitIsRememberedForTheCurrentVisibilityInterval() {
        val tracker = VisibleChunkLoadTracker()
        tracker.retainVisible(setOf(3))
        assertFalse(tracker.shouldLoad(3, isCached = true))
        assertFalse("if subsequently evicted, it remains covered for this interval",
            tracker.shouldLoad(3, isCached = false))
    }
}
