package com.strategosmaximum.app

/** Bounds retries for transient province-chunk IO/decode failures. */
internal class ChunkLoadRetryPolicy(private val maximumAttempts: Int = 3) {
    private val attempts = HashMap<Int, Int>()

    init { require(maximumAttempts > 0) }

    @Synchronized fun canAttempt(chunkIndex: Int): Boolean =
        (attempts[chunkIndex] ?: 0) < maximumAttempts

    @Synchronized fun recordFailure(chunkIndex: Int): Int {
        val next = minOf(maximumAttempts, (attempts[chunkIndex] ?: 0) + 1)
        attempts[chunkIndex] = next
        return next
    }

    @Synchronized fun recordSuccess(chunkIndex: Int) {
        attempts.remove(chunkIndex)
    }

    @Synchronized fun attemptsFor(chunkIndex: Int): Int = attempts[chunkIndex] ?: 0

    @Synchronized fun exhaustedCount(): Int = attempts.values.count { it >= maximumAttempts }
}
