package com.strategosmaximum.app

import org.junit.Assert.assertArrayEquals
import org.junit.Test

class ProvinceChunkBudgetPolicyTest {
    @Test fun overviewIsDrawnBeforeProgressivelyLoadedDetail() {
        assertArrayEquals(
            intArrayOf(90, 91, 1, 2, 3, 4),
            ProvinceChunkBudgetPolicy.selectVisible(
                intArrayOf(1, 2, 3, 4), intArrayOf(90, 91, 90)
            )
        )
    }

    @Test fun duplicateChunksAcrossLevelsAreRequestedOnlyOnce() {
        assertArrayEquals(
            intArrayOf(90, 1, 2),
            ProvinceChunkBudgetPolicy.selectVisible(
                intArrayOf(1, 2), intArrayOf(90, 1)
            )
        )
    }

    @Test fun everyVisibleDetailChunkRemainsEligibleWhenDetailSetExceedsOldLimit() {
        val detail = IntArray(48) { it }
        val overview = intArrayOf(90, 91)
        val selected = ProvinceChunkBudgetPolicy.selectVisible(detail, overview)

        assertArrayEquals(intArrayOf(90, 91), selected.copyOfRange(0, 2))
        assertArrayEquals(detail, selected.copyOfRange(2, selected.size))
    }
}
