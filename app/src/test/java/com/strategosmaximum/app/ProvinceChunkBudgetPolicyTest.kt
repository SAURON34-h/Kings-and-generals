package com.strategosmaximum.app

import org.junit.Assert.assertArrayEquals
import org.junit.Test

class ProvinceChunkBudgetPolicyTest {
    @Test fun oversubscribedDetailViewportUsesOnlyOverviewChunks() {
        assertArrayEquals(
            intArrayOf(90, 91),
            ProvinceChunkBudgetPolicy.selectVisible(
                intArrayOf(1, 2, 3, 4), intArrayOf(90, 91, 90), 3
            )
        )
    }

    @Test fun boundedDetailViewportKeepsFallbackUntilDetailIsReady() {
        assertArrayEquals(
            intArrayOf(1, 2, 90),
            ProvinceChunkBudgetPolicy.selectVisible(intArrayOf(1, 2), intArrayOf(90, 1), 2)
        )
    }
}
