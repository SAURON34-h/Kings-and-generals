package com.strategosmaximum.app

import org.junit.Assert.assertEquals
import org.junit.Test

class ProvinceLodSelectorTest {
    @Test fun hysteresisPreventsThresholdFlapping() {
        val selector = ProvinceLodSelector()
        assertEquals(1, selector.select(1.0F))
        assertEquals(1, selector.select(2.59F))
        assertEquals(0, selector.select(2.6F))
        assertEquals(0, selector.select(2.3F))
        assertEquals(0, selector.select(2.01F))
        assertEquals(1, selector.select(2.0F))
        assertEquals(1, selector.select(2.4F))
    }

    @Test fun invalidZoomDoesNotChangeCurrentLod() {
        val selector = ProvinceLodSelector()
        assertEquals(0, selector.select(3.0F))
        assertEquals(0, selector.select(Float.NaN))
        assertEquals(0, selector.current())
    }
}
