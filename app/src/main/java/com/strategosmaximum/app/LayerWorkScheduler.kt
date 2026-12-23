package com.strategosmaximum.app

import java.util.ArrayDeque

/**
 * Bounded, fair queue for map-layer IO work.
 *
 * Pending quotas include queued and currently executing requests. A request
 * remains pending until complete() is called, preventing duplicate work while
 * it is in flight. Dispatch rotates between layers so a busy Province queue
 * cannot starve later layer types.
 */
internal class LayerWorkScheduler(
    private val maximumPending: Int = 64,
    private val maximumPendingPerLayer: Int = 32
) {
    enum class Layer { PROVINCE, TOPOLOGY, ELEVATION, TERRAIN, POLITICAL }

    internal data class Request(
        val layer: Layer,
        val key: Int,
        val action: () -> Unit
    )

    private val queues = Array(Layer.values().size) { ArrayDeque<Request>() }
    private val pendingKeys = Array(Layer.values().size) { HashSet<Int>() }
    private var pendingCount = 0
    private var nextLayerIndex = 0

    init {
        require(maximumPending > 0)
        require(maximumPendingPerLayer > 0)
        require(maximumPendingPerLayer <= maximumPending)
    }

    @Synchronized
    fun enqueue(layer: Layer, key: Int, action: () -> Unit): Boolean {
        val index = layer.ordinal
        if (pendingCount >= maximumPending ||
            pendingKeys[index].size >= maximumPendingPerLayer ||
            !pendingKeys[index].add(key)
        ) return false

        queues[index].addLast(Request(layer, key, action))
        pendingCount++
        return true
    }

    /** Returns the next request using round-robin layer selection. */
    @Synchronized
    fun pollNext(): Request? {
        for (offset in queues.indices) {
            val index = (nextLayerIndex + offset) % queues.size
            val queue = queues[index]
            if (queue.isNotEmpty()) {
                nextLayerIndex = (index + 1) % queues.size
                return queue.removeFirst()
            }
        }
        return null
    }

    /** Releases the de-duplication key and quota after success or failure. */
    @Synchronized
    fun complete(request: Request) {
        if (pendingKeys[request.layer.ordinal].remove(request.key)) {
            pendingCount--
        }
    }

    @Synchronized
    fun pendingCount(): Int = pendingCount

    @Synchronized
    fun queuedCount(): Int = queues.sumOf { it.size }
}
