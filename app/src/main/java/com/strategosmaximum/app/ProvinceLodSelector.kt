package com.strategosmaximum.app

/** Two-level zoom hysteresis prevents rapid LOD switching around one threshold. */
internal class ProvinceLodSelector(
    private val enterCloseDetailZoom: Float = 2.6F,
    private val returnToOverviewZoom: Float = 2.0F
) {
    init {
        require(enterCloseDetailZoom > returnToOverviewZoom)
        require(returnToOverviewZoom >= 1.0F)
    }

    private var selectedLod = 1

    @Synchronized fun select(zoom: Float): Int {
        if (!zoom.isFinite()) return selectedLod
        if (selectedLod == 1 && zoom >= enterCloseDetailZoom) selectedLod = 0
        else if (selectedLod == 0 && zoom <= returnToOverviewZoom) selectedLod = 1
        return selectedLod
    }

    @Synchronized fun current(): Int = selectedLod
}
