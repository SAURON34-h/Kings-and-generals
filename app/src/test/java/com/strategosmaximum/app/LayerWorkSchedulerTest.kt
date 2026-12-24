package com.strategosmaximum.app

import java.util.concurrent.CancellationException
import org.junit.Assert.*
import org.junit.Test

class LayerWorkSchedulerTest {

 @Test fun failedChunkRetriesAreBoundedAndSuccessResetsItsBudget(){
  val policy=ChunkLoadRetryPolicy(maximumAttempts=3)
  assertTrue(policy.canAttempt(17))
  assertEquals(1,policy.recordFailure(17))
  assertTrue(policy.canAttempt(17))
  assertEquals(2,policy.recordFailure(17))
  assertTrue(policy.canAttempt(17))
  assertEquals(3,policy.recordFailure(17))
  assertFalse(policy.canAttempt(17))
  assertEquals(0,policy.attemptsFor(18))
  policy.recordSuccess(17)
  assertTrue(policy.canAttempt(17))
  assertEquals(0,policy.attemptsFor(17))
 }

 @Test fun roundRobinPreventsProvinceQueueFromStarvingOtherLayers(){
  val s=LayerWorkScheduler(16,8)
  repeat(3){assertTrue(s.enqueue(LayerWorkScheduler.Layer.PROVINCE,it) {})}
  repeat(2){assertTrue(s.enqueue(LayerWorkScheduler.Layer.TOPOLOGY,it) {})}
  val order=buildList{repeat(5){add(s.pollNext()!!.layer)}}
  assertEquals(listOf(LayerWorkScheduler.Layer.PROVINCE,LayerWorkScheduler.Layer.TOPOLOGY,
   LayerWorkScheduler.Layer.PROVINCE,LayerWorkScheduler.Layer.TOPOLOGY,LayerWorkScheduler.Layer.PROVINCE),order)
 }
 @Test fun enforcesGlobalAndPerLayerPendingQuotas(){
  val s=LayerWorkScheduler(3,2)
  assertTrue(s.enqueue(LayerWorkScheduler.Layer.PROVINCE,1){})
  assertTrue(s.enqueue(LayerWorkScheduler.Layer.PROVINCE,2){})
  assertFalse(s.enqueue(LayerWorkScheduler.Layer.PROVINCE,3){})
  assertTrue(s.enqueue(LayerWorkScheduler.Layer.TOPOLOGY,1){})
  assertFalse(s.enqueue(LayerWorkScheduler.Layer.ELEVATION,1){})
  assertEquals(3,s.pendingCount());assertEquals(3,s.queuedCount())
 }
 @Test fun deduplicatesQueuedAndInFlightKeysUntilCompletion(){
  val s=LayerWorkScheduler();val l=LayerWorkScheduler.Layer.PROVINCE
  assertTrue(s.enqueue(l,9){});val active=s.pollNext()!!
  assertFalse(s.enqueue(l,9){});s.complete(active);assertTrue(s.enqueue(l,9){})
 }
 @Test fun priorityIsAppliedWithinLayerAndLowerPriorityCannotStarve(){
  val s=LayerWorkScheduler(maximumHighPriorityBurst=2);val l=LayerWorkScheduler.Layer.PROVINCE
  assertTrue(s.enqueue(l,1,LayerWorkScheduler.Priority.NORMAL){})
  assertTrue(s.enqueue(l,2,LayerWorkScheduler.Priority.LOW){})
  repeat(3){assertTrue(s.enqueue(l,10+it,LayerWorkScheduler.Priority.HIGH){})}
  assertEquals(LayerWorkScheduler.Priority.HIGH,s.pollNext()!!.priority)
  assertEquals(LayerWorkScheduler.Priority.HIGH,s.pollNext()!!.priority)
  assertEquals(LayerWorkScheduler.Priority.NORMAL,s.pollNext()!!.priority)
  assertEquals(LayerWorkScheduler.Priority.HIGH,s.pollNext()!!.priority)
  assertEquals(LayerWorkScheduler.Priority.LOW,s.pollNext()!!.priority)
 }
 @Test fun retainOnlyCancelsObsoleteQueuedAndInFlightWork(){
  val s=LayerWorkScheduler();val l=LayerWorkScheduler.Layer.PROVINCE
  repeat(3){assertTrue(s.enqueue(l,it+1){})};val active=s.pollNext()!!
  assertEquals(2,s.retainOnly(l,setOf(3)));assertTrue(active.cancellation.isCancelled)
  assertEquals(2,s.pendingCount());assertEquals(1,s.queuedCount())
  s.complete(active);assertEquals(1,s.pendingCount());assertEquals(3,s.pollNext()!!.key)
 }
 @Test fun cancellationTokenCanInterruptWorkerAndReleasesQuota(){
  val s=LayerWorkScheduler(1,1);val l=LayerWorkScheduler.Layer.PROVINCE
  assertTrue(s.enqueue(l,4){token->token.throwIfCancelled()})
  val request=s.pollNext()!!;assertTrue(s.cancel(l,4))
  try{request.action(request.cancellation)}catch(_:CancellationException){}finally{s.complete(request)}
  assertTrue(s.enqueue(LayerWorkScheduler.Layer.TOPOLOGY,4){})
 }
 @Test fun shutdownCancelsWorkAndRejectsNewRequests(){
  val s=LayerWorkScheduler();val l=LayerWorkScheduler.Layer.PROVINCE
  assertTrue(s.enqueue(l,1){});val active=s.pollNext()!!;assertTrue(s.enqueue(l,2){})
  s.shutdown();assertTrue(active.cancellation.isCancelled);assertFalse(s.enqueue(l,3){})
  assertNull(s.pollNext());assertEquals(1,s.pendingCount())
  s.complete(active);assertEquals(0,s.pendingCount());assertTrue(s.isShutdown())
 }
 @Test fun staleDuplicateCompletionCannotReleaseReusedKeyQuota(){
  val s=LayerWorkScheduler(1,1);val l=LayerWorkScheduler.Layer.PROVINCE
  assertTrue(s.enqueue(l,7){});val old=s.pollNext()!!;s.complete(old)
  assertTrue(s.enqueue(l,7){});s.complete(old)
  assertEquals(1,s.pendingCount());assertFalse(s.enqueue(l,8){})
 }
}
