package com.strategosmaximum.app

import java.util.ArrayDeque
import java.util.concurrent.CancellationException
import java.util.concurrent.atomic.AtomicBoolean

internal class LayerWorkScheduler(
    private val maximumPending: Int = 64,
    private val maximumPendingPerLayer: Int = 32,
    private val maximumHighPriorityBurst: Int = 4
) {
    enum class Layer { PROVINCE, TOPOLOGY, ELEVATION, TERRAIN, POLITICAL }
    enum class Priority { HIGH, NORMAL, LOW }
    internal class CancellationToken {
        private val cancelled=AtomicBoolean(false)
        val isCancelled:Boolean get()=cancelled.get()
        internal fun cancel(){cancelled.set(true)}
        fun throwIfCancelled(){if(isCancelled)throw CancellationException("map-layer request cancelled")}
    }
    internal class Request(
        val layer:Layer,val key:Int,val priority:Priority,val cancellation:CancellationToken,
        internal val action:(CancellationToken)->Unit
    ){internal var started=false}
    private val queues=Array(Layer.values().size){Array(Priority.values().size){ArrayDeque<Request>()}}
    private val pendingByKey=Array(Layer.values().size){HashMap<Int,Request>()}
    private val highPriorityBursts=IntArray(Layer.values().size)
    private var pendingCount=0
    private var nextLayerIndex=0
    private var closed=false
    init {
        require(maximumPending>0)
        require(maximumPendingPerLayer>0&&maximumPendingPerLayer<=maximumPending)
        require(maximumHighPriorityBurst>0)
    }
    @Synchronized fun enqueue(layer:Layer,key:Int,priority:Priority=Priority.NORMAL,action:(CancellationToken)->Unit):Boolean {
        val i=layer.ordinal
        if(closed||pendingCount>=maximumPending||pendingByKey[i].size>=maximumPendingPerLayer||pendingByKey[i].containsKey(key))return false
        val r=Request(layer,key,priority,CancellationToken(),action)
        pendingByKey[i][key]=r;queues[i][priority.ordinal].addLast(r);pendingCount++;return true
    }
    @Synchronized fun pollNext():Request? {
        if(closed)return null
        for(offset in queues.indices){
            val i=(nextLayerIndex+offset)%queues.size
            val r=takeForLayer(i)?:continue
            r.started=true;nextLayerIndex=(i+1)%queues.size;return r
        }
        return null
    }
    private fun takeForLayer(i:Int):Request? {
        val high=queues[i][Priority.HIGH.ordinal]
        val normal=queues[i][Priority.NORMAL.ordinal]
        val low=queues[i][Priority.LOW.ordinal]
        val lower=normal.isNotEmpty()||low.isNotEmpty()
        return if(high.isNotEmpty()&&(!lower||highPriorityBursts[i]<maximumHighPriorityBurst)){
            highPriorityBursts[i]++;high.removeFirst()
        }else if(normal.isNotEmpty()){
            highPriorityBursts[i]=0;normal.removeFirst()
        }else if(low.isNotEmpty()){
            highPriorityBursts[i]=0;low.removeFirst()
        }else if(high.isNotEmpty()){
            highPriorityBursts[i]=1;high.removeFirst()
        }else null
    }
    @Synchronized fun retainOnly(layer:Layer,retainedKeys:Set<Int>):Int {
        val i=layer.ordinal;var cancelled=0
        val iterator=pendingByKey[i].entries.iterator()
        while(iterator.hasNext()){
            val entry=iterator.next();if(entry.key in retainedKeys)continue
            val r=entry.value;r.cancellation.cancel();cancelled++
            if(!r.started){queues[i][r.priority.ordinal].remove(r);iterator.remove();pendingCount--}
        }
        return cancelled
    }
    @Synchronized fun cancel(layer:Layer,key:Int):Boolean {
        val i=layer.ordinal;val r=pendingByKey[i][key]?:return false
        r.cancellation.cancel()
        if(!r.started){queues[i][r.priority.ordinal].remove(r);pendingByKey[i].remove(key);pendingCount--}
        return true
    }
    @Synchronized fun shutdown(){
        if(closed)return
        closed=true
        for(i in queues.indices){
            for(p in Priority.values())queues[i][p.ordinal].clear()
            val iterator=pendingByKey[i].entries.iterator()
            while(iterator.hasNext()){
                val r=iterator.next().value;r.cancellation.cancel()
                if(!r.started){iterator.remove();pendingCount--}
            }
        }
    }
    /** Identity checking prevents stale completion from releasing a reused key. */
    @Synchronized fun complete(request:Request){
        val i=request.layer.ordinal
        if(pendingByKey[i][request.key]===request){pendingByKey[i].remove(request.key);pendingCount--}
    }
    @Synchronized fun pendingCount()=pendingCount
    @Synchronized fun queuedCount()=queues.sumOf{layer->layer.sumOf{it.size}}
    @Synchronized fun isShutdown()=closed
}
