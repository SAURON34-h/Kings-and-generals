package com.strategosmaximum.app

/** Selects a bounded detail set; an oversubscribed viewport degrades to overview. */
internal object ProvinceChunkBudgetPolicy {
    fun selectVisible(primary: IntArray, overview: IntArray, maximumDetailChunks: Int): IntArray {
        require(maximumDetailChunks > 0)
        if (primary.size > maximumDetailChunks) return overview.distinct().toIntArray()
        return (primary.asSequence() + overview.asSequence()).distinct().toList().toIntArray()
    }
}
