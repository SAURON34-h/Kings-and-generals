package com.strategosmaximum.app

import android.app.Activity
import android.app.AlertDialog
import android.content.res.AssetManager
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import android.view.ViewGroup
import android.graphics.Color
import android.view.Gravity
import android.widget.FrameLayout
import android.widget.TextView
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicLong
import java.io.ByteArrayOutputStream
import java.io.InputStream

class MainActivity : Activity() {
    private lateinit var mapSurface: AccessibleMapSurface
    private lateinit var mapRenderer: NativeMapSurfaceRenderer
    private lateinit var scaleDetector: ScaleGestureDetector
    private var cameraZoom = 1.0F
    private var cameraPanX = 0.0F
    private var cameraPanY = 0.0F
    private var selectedProvinceId = -1
    private var lastTouchX = 0.0F
    private var lastTouchY = 0.0F
    private var dragStarted = false
    private var multiTouchOccurred = false
    private lateinit var mapErrorView: TextView
    private lateinit var mapStatusView: TextView
    private lateinit var mapDiagnosticsView: TextView

    private companion object {
        const val MAX_CAMERA_ZOOM = 32.0F
        const val FIT_ZOOM_EPSILON = 0.01F
        const val STATE_CAMERA_ZOOM = "strategos.camera.zoom"
        const val STATE_CAMERA_PAN_X = "strategos.camera.pan_x"
        const val STATE_CAMERA_PAN_Y = "strategos.camera.pan_y"
        const val STATE_SELECTED_PROVINCE = "strategos.map.selected_province"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        cameraZoom = savedInstanceState?.getFloat(STATE_CAMERA_ZOOM, 1.0F)
            ?.coerceIn(1.0F, MAX_CAMERA_ZOOM) ?: 1.0F
        cameraPanX = savedInstanceState?.getFloat(STATE_CAMERA_PAN_X, 0.0F)
            ?.coerceIn(-1.0F, 1.0F) ?: 0.0F
        cameraPanY = savedInstanceState?.getFloat(STATE_CAMERA_PAN_Y, 0.0F)
            ?.coerceIn(-1.0F, 1.0F) ?: 0.0F
        selectedProvinceId = savedInstanceState?.getInt(STATE_SELECTED_PROVINCE, -1) ?: -1
        if (cameraZoom <= 1.0F + FIT_ZOOM_EPSILON) {
            cameraPanX = 0.0F
            cameraPanY = 0.0F
        }
        setContentView(TextView(this).apply {
            text = "Verifying map package…"
            textSize = 16.0F
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.rgb(22, 30, 40))
            setPadding(24, 24, 24, 24)
        })
        startLayerPackageInitialization()
    }

    private fun initializeMap(stgMap02Manifest: ByteArray) {
        mapRenderer = NativeMapSurfaceRenderer(
            assets, stgMap02Manifest, cameraZoom, cameraPanX, cameraPanY,
            selectedProvinceId, {
                mapSurface.requestRender()
                if (::mapSurface.isInitialized) mapSurface.refreshProvinceNodes()
            },
            { zoom, panX, panY ->
                runOnUiThread {
                    cameraZoom = zoom
                    cameraPanX = panX
                    cameraPanY = panY
                }
            },
            { diagnostics ->
                runOnUiThread {
                    if (::mapDiagnosticsView.isInitialized) mapDiagnosticsView.text = diagnostics
                }
            }
        ) { message ->
            runOnUiThread { showMapError(message) }
        }
        mapSurface = AccessibleMapSurface(this).apply {
            setProvinceBoundsProvider { mapRenderer.visibleProvinceBounds(width, height) }
            setProvinceHitTestProvider { x, y -> mapRenderer.hitTestAccessible(x, y) }
            setProvinceSelectionAction { provinceId -> selectProvinceFromAccessibility(provinceId) }
            isFocusable = true
            isClickable = true
            importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_YES
            contentDescription = "Interactive province map. Double tap to select the province at the center of the map."
            setEGLContextClientVersion(3)
            setRenderer(mapRenderer)
            renderMode = GLSurfaceView.RENDERMODE_WHEN_DIRTY
            layoutParams = ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            )
        }
        scaleDetector = ScaleGestureDetector(this,
            object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
                override fun onScale(detector: ScaleGestureDetector): Boolean {
                    val nextZoom = (cameraZoom * detector.scaleFactor)
                        .coerceIn(1.0F, MAX_CAMERA_ZOOM)
                    cameraZoom = nextZoom
                    // Preserve the world point under the pinch centroid. Computing the
                    // new pan on the GL thread uses the same native pan limits as drawing
                    // and chunk selection, avoiding aspect-ratio/edge drift.
                    val focusX = detector.focusX
                    val focusY = detector.focusY
                    mapSurface.queueEvent {
                        mapRenderer.zoomAt(nextZoom, focusX, focusY,
                            mapSurface.width, mapSurface.height)
                    }
                    mapSurface.requestRender()
                    mapSurface.refreshProvinceNodes()
                    return true
                }
            })
        mapSurface.setOnClickListener {
            mapSurface.queueEvent {
                mapRenderer.hitTestWhenReady(
                    mapSurface.width * 0.5F, mapSurface.height * 0.5F
                ) { provinceId ->
                    mapSurface.queueEvent {
                        selectedProvinceId = provinceId
                        mapRenderer.setSelectedProvince(provinceId)
                        mapSurface.requestRender()
                        runOnUiThread {
                            val message = if (provinceId >= 0)
                                "Selected province: $provinceId"
                            else "No province at map center"
                            mapStatusView.text = message
                            mapSurface.contentDescription =
                                "Interactive province map. $message. Double tap to select the center province."
                        }
                    }
                }
            }
        }
        mapSurface.setOnTouchListener { _, event ->
            scaleDetector.onTouchEvent(event)
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    lastTouchX = event.x; lastTouchY = event.y
                    dragStarted = false
                    multiTouchOccurred = false
                }
                MotionEvent.ACTION_POINTER_DOWN -> {
                    // Any gesture involving multiple fingers must never become a tap,
                    // even if the final finger is released without moving.
                    multiTouchOccurred = true
                    dragStarted = false
                }
                MotionEvent.ACTION_MOVE -> {
                    if (event.pointerCount == 1 && !scaleDetector.isInProgress) {
                        val dx = event.x - lastTouchX
                        val dy = event.y - lastTouchY
                        if (abs(dx) + abs(dy) > 1.5F) dragStarted = true
                        if (dragStarted) {
                            // Pan limits are calculated on the GL thread. Do not divide
                            // by limits from the previous zoom while a pinch update is queued.
                            val limitsMatchZoom =
                                abs(mapRenderer.panLimitZoom - cameraZoom) < 0.001F
                            if (limitsMatchZoom && cameraZoom > 1.001F &&
                                mapSurface.width > 0 && mapSurface.height > 0) {
                                val panLimitX = mapRenderer.panLimitX
                                val panLimitY = mapRenderer.panLimitY
                                // Any positive overflow is valid pan travel, including
                                // the small range immediately above the fit threshold.
                                if (panLimitX > 0.0F) {
                                    cameraPanX = (cameraPanX + dx * 2.0F /
                                        mapSurface.width / panLimitX).coerceIn(-1.0F, 1.0F)
                                }
                                if (panLimitY > 0.0F) {
                                    cameraPanY = (cameraPanY - dy * 2.0F /
                                        mapSurface.height / panLimitY).coerceIn(-1.0F, 1.0F)
                                }
                                updateCamera()
                            }
                        }
                        lastTouchX = event.x
                        lastTouchY = event.y
                    } else {
                        // Never carry a multi-touch centroid into the next one-finger drag.
                        dragStarted = false
                    }
                }
                MotionEvent.ACTION_POINTER_UP -> {
                    val remainingPointer = if (event.actionIndex == 0) 1 else 0
                    if (remainingPointer < event.pointerCount) {
                        lastTouchX = event.getX(remainingPointer)
                        lastTouchY = event.getY(remainingPointer)
                    }
                    // Require fresh movement after pinch completion; this prevents the
                    // distance from the original ACTION_DOWN from becoming a huge pan.
                    dragStarted = false
                }
                MotionEvent.ACTION_UP -> {
                    if (dragStarted) mapSurface.refreshProvinceNodes()
                    if (!dragStarted && !multiTouchOccurred && !scaleDetector.isInProgress) {
                        val tapX = event.x
                        val tapY = event.y
                        mapSurface.queueEvent {
                            mapRenderer.hitTestWhenReady(tapX, tapY) { provinceId ->
                                mapSurface.queueEvent {
                                    selectedProvinceId = provinceId
                                    mapRenderer.setSelectedProvince(provinceId)
                                    mapSurface.requestRender()
                                    runOnUiThread {
                                        mapStatusView.text = if (provinceId >= 0)
                                            "Selected province: $provinceId"
                                        else "No province at this location"
                                    }
                                }
                            }
                        }
                    }
                    dragStarted = false
                }
                MotionEvent.ACTION_CANCEL -> dragStarted = false
            }
            true
        }
        val root = FrameLayout(this)
        root.addView(mapSurface, FrameLayout.LayoutParams(-1, -1))
        mapErrorView = TextView(this).apply {
            setTextColor(Color.WHITE)
            textSize = 16.0F
            gravity = Gravity.CENTER
            setBackgroundColor(Color.rgb(35, 25, 25))
            visibility = TextView.GONE
            setPadding(24, 24, 24, 24)
        }
        root.addView(mapErrorView, FrameLayout.LayoutParams(-1, -1))
        mapStatusView = TextView(this).apply {
            accessibilityLiveRegion = View.ACCESSIBILITY_LIVE_REGION_POLITE
            text = "STGLYR01 Province payload verified · tap a province"
            setTextColor(Color.WHITE)
            textSize = 14.0F
            setBackgroundColor(Color.argb(190, 12, 20, 28))
            setPadding(16, 10, 16, 10)
        }
        root.addView(mapStatusView, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT,
            Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL
        ).apply { bottomMargin = 20 })
        mapDiagnosticsView = TextView(this).apply {
            text = "CPU cache: waiting for renderer"
            setTextColor(Color.WHITE)
            textSize = 11.0F
            setBackgroundColor(Color.argb(205, 12, 20, 28))
            setPadding(12, 8, 12, 8)
            isClickable = true
            contentDescription = "Map cache diagnostics. Tap to inspect failed province chunks and retry visible failures."
            setOnClickListener {
                AlertDialog.Builder(this@MainActivity)
                    .setTitle("Province chunk recovery")
                    .setMessage(mapRenderer.failureSummary())
                    .setPositiveButton("Retry visible failures") { _, _ ->
                        mapRenderer.retryFailedVisibleChunks()
                        mapStatusView.text = "Retrying quarantined visible chunks"
                    }
                    .setNegativeButton("Close", null)
                    .show()
            }
        }
        root.addView(mapDiagnosticsView, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT,
            Gravity.TOP or Gravity.START
        ).apply { topMargin = 12; leftMargin = 12 })
        setContentView(root)
    }

    private fun readBoundedAsset(path: String, maximumBytes: Int): ByteArray? {
        return assets.open(path).use { input ->
            val output = ByteArrayOutputStream(minOf(maximumBytes, 64 * 1024))
            val buffer = ByteArray(8192)
            var total = 0
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                if (count == 0) continue
                if (count > maximumBytes - total) return null
                output.write(buffer, 0, count)
                total += count
            }
            output.toByteArray()
        }
    }

    private fun startLayerPackageInitialization() {
        Thread({
            try {
                val catalog = readBoundedAsset(
                    "maps/organic_400_stgmap02/layers.stglayer", 64 * 1024
                ) ?: throw IllegalStateException("STGLYR01 catalog exceeds 64 KiB")
                val result = NativeBridge.nativePreflightStgLayerPackage(
                    assets, catalog, "maps/organic_400_stgmap02"
                )
                val provinceVerified = result.size >= 9 && result[4] == 1 &&
                    result[5] == 1 && result[6] == 0
                val ready = result.size >= 9 && result[0] == 0 && result[1] == 0 &&
                    result[2] == 1 && provinceVerified
                if (!ready) {
                    throw IllegalStateException(
                        "STGLYR01 rejected Province payload (catalog=${result.getOrNull(0)}, " +
                            "preflight=${result.getOrNull(1)})."
                    )
                }
                val manifest = readBoundedAsset(
                    "maps/organic_400_stgmap02/map.stgmap2", 8 * 1024 * 1024
                ) ?: throw IllegalStateException("STGMAP02 manifest exceeds 8 MiB")
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) initializeMap(manifest)
                }
            } catch (error: Exception) {
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        showFatalMapError("Map package verification failed: " +
                            (error.message ?: "unknown error"))
                    }
                }
            }
        }, "stglayer-package-init").apply { isDaemon = true }.start()
    }

    private fun showFatalMapError(message: String) {
        setContentView(TextView(this).apply {
            text = message
            textSize = 16.0F
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.rgb(35, 25, 25))
            setPadding(24, 24, 24, 24)
        })
    }

    private fun showMapError(message: String) {
        if (!::mapErrorView.isInitialized) return
        mapErrorView.text = message
        mapErrorView.visibility = TextView.VISIBLE
    }

    private fun selectProvinceFromAccessibility(provinceId: Int) {
        if (provinceId < 0) return
        selectedProvinceId = provinceId
        mapSurface.queueEvent {
            mapRenderer.setSelectedProvince(provinceId)
            mapSurface.requestRender()
        }
        mapStatusView.text = "Selected province: $provinceId"
    }

    private fun updateCamera() {
        if (!::mapSurface.isInitialized) return
        val zoom = cameraZoom
        val panX = cameraPanX
        val panY = cameraPanY
        mapSurface.queueEvent { mapRenderer.applyCamera(zoom, panX, panY) }
        mapSurface.requestRender()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        outState.putFloat(STATE_CAMERA_ZOOM, cameraZoom)
        outState.putFloat(STATE_CAMERA_PAN_X, cameraPanX)
        outState.putFloat(STATE_CAMERA_PAN_Y, cameraPanY)
        outState.putInt(STATE_SELECTED_PROVINCE, selectedProvinceId)
        super.onSaveInstanceState(outState)
    }

    override fun onResume() {
        super.onResume()
        if (::mapSurface.isInitialized) mapSurface.onResume()
    }
    override fun onPause() {
        if (::mapSurface.isInitialized) mapSurface.onPause()
        super.onPause()
    }
    override fun onDestroy() {
        if (::mapSurface.isInitialized) mapRenderer.release()
        super.onDestroy()
    }
}

private class NativeMapSurfaceRenderer(
    private val assets: AssetManager,
    private val stgMap02ManifestData: ByteArray,
    initialZoom: Float,
    initialPanX: Float,
    initialPanY: Float,
    initialSelectedProvince: Int,
    private val requestFrame: () -> Unit,
    private val onCameraChanged: (Float, Float, Float) -> Unit,
    private val onDiagnosticsChanged: (String) -> Unit,
    private val onMapError: (String) -> Unit
) : GLSurfaceView.Renderer {
    private var nativeHandle = 0L
    private var stgMap02IndexHandle = 0L
    private val stgMap02Lock = Any()
    private val pendingChunkLoads = ConcurrentHashMap.newKeySet<Int>()
    private val visibleChunkLoadTracker = VisibleChunkLoadTracker()
    private val failedChunkLoads = ConcurrentHashMap.newKeySet<Int>()
    private val failedChunkReasons = ConcurrentHashMap<Int, String>()
    private val chunkLoadRetryPolicy = ChunkLoadRetryPolicy(maximumAttempts = 3)
    private val provinceLodSelector = ProvinceLodSelector()
    private val layerWorkScheduler = LayerWorkScheduler(maximumPending = 64, maximumPendingPerLayer = 32)
    private val schedulerLock = Any()
    private var layerWorkerActive = false
    @Volatile private var released = false
    private val totalChunkLoads = AtomicLong(0L)
    private val chunkLoader = ThreadPoolExecutor(
        1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue(1)
    )
    @Volatile private var viewportAspect = 1.0F
    @Volatile var visibleChunkIndices: IntArray = intArrayOf()
        private set
    @Volatile private var selectedProvinceId = initialSelectedProvince
    // Preserve camera state both across EGL recreation and Activity recreation.
    @Volatile private var desiredZoom = initialZoom
    @Volatile private var desiredPanX = initialPanX
    @Volatile private var desiredPanY = initialPanY
    @Volatile var panLimitZoom: Float = -1.0F
        private set
    @Volatile var panLimitX: Float = 0.0F
        private set
    @Volatile var panLimitY: Float = 0.0F
        private set
    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeAbandonContext(nativeHandle)
            NativeBridge.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
        synchronized(stgMap02Lock) {
            if(stgMap02IndexHandle!=0L)NativeBridge.nativeDestroyStgMap02Index(stgMap02IndexHandle)
            stgMap02IndexHandle=NativeBridge.nativeCreateStgMap02Index(stgMap02ManifestData)
            nativeHandle=if(stgMap02IndexHandle!=0L)NativeBridge.nativeCreateStgMap02Renderer(stgMap02IndexHandle) else 0L
        }
        panLimitZoom = -1.0F
        if(stgMap02IndexHandle==0L) {
            onMapError("STGMAP02 manifest or chunk directory could not be loaded.")
        } else if(nativeHandle==0L) {
            onMapError("STGMAP02 renderer could not be initialized.")
        } else {
            // A new EGL context creates a fresh native camera. Restore the last
            // requested view before the first frame is drawn.
            NativeBridge.nativeSetCamera(nativeHandle, desiredZoom, desiredPanX, desiredPanY)
            NativeBridge.nativeSetSelectedProvince(nativeHandle, selectedProvinceId)
            panLimitZoom = -1.0F
            refreshPanLimits(desiredZoom)
            refreshVisibleChunks()
        }
    }
    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeResize(nativeHandle, width, height)
            if (width > 0 && height > 0) viewportAspect = width.toFloat() / height.toFloat()
            panLimitZoom = -1.0F
            refreshPanLimits(desiredZoom)
            refreshVisibleChunks()
        }
    }
    override fun onDrawFrame(gl: GL10?) {
        if (nativeHandle == 0L) return
        val hasMoreCachedChunks = synchronized(stgMap02Lock) {
            val handle = stgMap02IndexHandle
            handle != 0L && NativeBridge.nativeDrawStgMap02(
                nativeHandle, handle, visibleChunkIndices
            )
        }
        if (hasMoreCachedChunks) requestFrame()
    }
    fun applyCamera(zoom: Float, panX: Float, panY: Float) {
        desiredZoom = zoom
        desiredPanX = panX
        desiredPanY = panY
        if (nativeHandle != 0L) {
            NativeBridge.nativeSetCamera(nativeHandle, zoom, panX, panY)
            refreshPanLimits(zoom)
            refreshVisibleChunks()
        }
    }
    /**
     * Apply pinch zoom around the gesture focus. The world-space point under the
     * focus remains stationary unless the required pan reaches a map boundary.
     * Runs on the GL thread so both old/new pan limits come from the native camera.
     */
    fun zoomAt(zoom: Float, focusX: Float, focusY: Float, width: Int, height: Int) {
        if (nativeHandle == 0L || width <= 0 || height <= 0) return
        val nextZoom = zoom.coerceIn(1.0F, 32.0F)
        val clipX = 2.0F * focusX / width.toFloat() - 1.0F
        val clipY = 1.0F - 2.0F * focusY / height.toFloat()
        val oldLimits = NativeBridge.nativeGetCameraPanLimits(nativeHandle, desiredZoom)
        val newLimits = NativeBridge.nativeGetCameraPanLimits(nativeHandle, nextZoom)
        if (oldLimits.size < 2 || newLimits.size < 2) return
        val oldPanClipX = desiredPanX * oldLimits[0]
        val oldPanClipY = desiredPanY * oldLimits[1]
        val worldAtFocusX = (clipX - oldPanClipX) / desiredZoom
        val worldAtFocusY = (clipY - oldPanClipY) / desiredZoom
        val requiredPanClipX = clipX - worldAtFocusX * nextZoom
        val requiredPanClipY = clipY - worldAtFocusY * nextZoom
        val nextPanX = if (newLimits[0] > 1.0e-6F)
            (requiredPanClipX / newLimits[0]).coerceIn(-1.0F, 1.0F) else 0.0F
        val nextPanY = if (newLimits[1] > 1.0e-6F)
            (requiredPanClipY / newLimits[1]).coerceIn(-1.0F, 1.0F) else 0.0F
        desiredZoom = nextZoom
        desiredPanX = nextPanX
        desiredPanY = nextPanY
        NativeBridge.nativeSetCamera(nativeHandle, nextZoom, nextPanX, nextPanY)
        refreshPanLimits(nextZoom)
        refreshVisibleChunks()
        onCameraChanged(nextZoom, nextPanX, nextPanY)
    }
    private fun refreshVisibleChunks() {
        if (stgMap02IndexHandle == 0L || viewportAspect <= 0.0F) {
            visibleChunkIndices = intArrayOf()
            return
        }
        val desiredLod = provinceLodSelector.select(desiredZoom)
        visibleChunkIndices = synchronized(stgMap02Lock) {
            val handle = stgMap02IndexHandle
            if (handle == 0L) return@synchronized intArrayOf()
            val primary = NativeBridge.nativeSelectVisibleChunks(
                handle, viewportAspect, desiredZoom, desiredPanX, desiredPanY, desiredLod
            )
            if (desiredLod != 0 || primary.isEmpty()) primary
            else {
                // Keep the already-resident overview visible while close-detail
                // chunks stream in. Drop it only after every primary chunk is cached.
                val complete = primary.all { NativeBridge.nativeIsStgMap02ChunkCached(handle, it) }
                if (complete) primary
                else {
                    val fallback = NativeBridge.nativeSelectVisibleChunks(
                        handle, viewportAspect, desiredZoom, desiredPanX, desiredPanY, 1
                    )
                    ProvinceChunkBudgetPolicy.selectVisible(primary, fallback)
                }
            }
        }
        scheduleVisibleChunkLoads(visibleChunkIndices)
    }
    private fun isChunkCached(chunkIndex: Int): Boolean = synchronized(stgMap02Lock) {
        val handle = stgMap02IndexHandle
        handle != 0L && NativeBridge.nativeIsStgMap02ChunkCached(handle, chunkIndex)
    }

    private fun scheduleVisibleChunkLoads(indices: IntArray) {
        if (released) return
        val retained = indices.toHashSet()
        visibleChunkLoadTracker.retainVisible(retained)
        layerWorkScheduler.retainOnly(LayerWorkScheduler.Layer.PROVINCE, retained)
        pendingChunkLoads.removeAll { it !in retained }
        for (chunkIndex in indices) {
            if (chunkIndex < 0 || chunkIndex in failedChunkLoads ||
                !chunkLoadRetryPolicy.canAttempt(chunkIndex) ||
                !visibleChunkLoadTracker.shouldLoad(chunkIndex, isChunkCached(chunkIndex))) continue
            val accepted = layerWorkScheduler.enqueue(
                LayerWorkScheduler.Layer.PROVINCE, chunkIndex,
                LayerWorkScheduler.Priority.HIGH
            ) { cancellation ->
                cancellation.throwIfCancelled()
                // Recheck because another request may have populated the cache.
                if (!isChunkCached(chunkIndex)) {
                    val relativePath = synchronized(stgMap02Lock) {
                        val handle = stgMap02IndexHandle
                        if (handle == 0L) null
                        else NativeBridge.nativeGetStgMap02ChunkPath(handle, chunkIndex)
                    }
                    if (relativePath.isNullOrBlank()) {
                        throw IllegalStateException("chunk path is missing")
                    }
                    val bytes = assets.open(
                        "maps/organic_400_stgmap02/" + relativePath
                    ).use { readBounded(it, 8 * 1024 * 1024, cancellation) }
                        ?: throw IllegalStateException("chunk exceeds the 8 MiB read limit")
                    cancellation.throwIfCancelled()
                    synchronized(stgMap02Lock) {
                        cancellation.throwIfCancelled()
                        val handle = stgMap02IndexHandle
                        if (handle != 0L) {
                            if (NativeBridge.nativeCacheStgMap02Chunk(handle, chunkIndex, bytes)) {
                                // Do not re-read a chunk that was already loaded during
                                // this continuous visibility interval if a larger working
                                // set later evicts it from the byte-bounded cache.
                                visibleChunkLoadTracker.recordLoaded(chunkIndex)
                                chunkLoadRetryPolicy.recordSuccess(chunkIndex)
                                failedChunkLoads.remove(chunkIndex)
                                failedChunkReasons.remove(chunkIndex)
                                totalChunkLoads.incrementAndGet()
                                refreshVisibleChunks()
                                requestFrame()
                            } else {
                                throw IllegalStateException("native chunk cache rejected the payload")
                            }
                        }
                    }
                }
            }
            if (accepted) pendingChunkLoads.add(chunkIndex)
        }
        dispatchNextLayerWork()
        refreshDiagnostics()
    }

    /**
     * Dispatches one fair-queue request at a time. Each request is isolated:
     * exceptions release its quota and do not stop other layers from progressing.
     */
    private fun dispatchNextLayerWork() {
        if (released) return
        val request = synchronized(schedulerLock) {
            if (layerWorkerActive) null
            else layerWorkScheduler.pollNext()?.also { layerWorkerActive = true }
        } ?: return

        try {
            chunkLoader.execute {
                try {
                    request.cancellation.throwIfCancelled()
                    request.action(request.cancellation)
                } catch (_: java.util.concurrent.CancellationException) {
                    // Obsolete viewport work is cancelled without a load-failure report.
                } catch (error: Exception) {
                    if (request.layer == LayerWorkScheduler.Layer.PROVINCE) {
                        chunkLoadRetryPolicy.recordFailure(request.key)
                        failedChunkLoads.add(request.key)
                        failedChunkReasons[request.key] = (error.message ?: error.javaClass.simpleName)
                            .replace('\n', ' ').take(160)
                    }
                    refreshDiagnostics()
                    requestFrame()                } finally {
                    layerWorkScheduler.complete(request)
                    if (request.layer == LayerWorkScheduler.Layer.PROVINCE) {
                        pendingChunkLoads.remove(request.key)
                    }
                    // Refill any quota-limited visible work before selecting the next layer.
                    if (!released) {
                        scheduleVisibleChunkLoads(visibleChunkIndices)
                        refreshDiagnostics()
                        completePendingTapIfReady()
                    }
                    synchronized(schedulerLock) { layerWorkerActive = false }
                    dispatchNextLayerWork()
                }
            }
        } catch (_: RejectedExecutionException) {
            layerWorkScheduler.complete(request)
            if (request.layer == LayerWorkScheduler.Layer.PROVINCE) {
                pendingChunkLoads.remove(request.key)
            }
            synchronized(schedulerLock) { layerWorkerActive = false }
            dispatchNextLayerWork()
        }
    }

    /** Explicit user recovery; ordinary camera refreshes never clear quarantine. */
    fun retryFailedVisibleChunks() {
        val visible = visibleChunkIndices
        val retryable = ChunkFailureVisibilityPolicy.visibleFailures(failedChunkLoads, visible)
        for (index in retryable) {
            failedChunkLoads.remove(index)
            failedChunkReasons.remove(index)
            chunkLoadRetryPolicy.recordSuccess(index)
        }
        scheduleVisibleChunkLoads(visible)
    }

    fun failureSummary(): String {
        if (failedChunkLoads.isEmpty()) {
            return "No quarantined province chunks. All current chunk loads have succeeded or are still pending."
        }
        val entries = failedChunkReasons.entries.sortedBy { it.key }.take(20)
        val details = entries.joinToString("\n") { (id, reason) -> "Chunk $id: $reason" }
        val remaining = failedChunkLoads.size - entries.size
        return buildString {
            append("${failedChunkLoads.size} province chunks are quarantined after repeated load failures.\n\n")
            append(details)
            if (remaining > 0) append("\n…and $remaining more.")
            append("\n\nRetry only reloads currently visible failed chunks.")
        }
    }

    private fun refreshDiagnostics() {
        val snapshot = synchronized(stgMap02Lock) {
            val handle = stgMap02IndexHandle
            if (handle == 0L) null else {
                val stats = NativeBridge.nativeGetStgMap02CacheStats(handle)
                val total = NativeBridge.nativeGetStgMap02ChunkTotalCount(handle)
                if (stats.size >= 7) Pair(stats, total) else null
            }
        }
        if (snapshot != null) {
            val stats = snapshot.first
            val residentMiB = stats[1].toDouble() / (1024.0 * 1024.0)
            val budgetMiB = stats[2].toDouble() / (1024.0 * 1024.0)
            onDiagnosticsChanged(
                "CPU cache: %.1f / %.1f MiB\nChunks: %d / %d  •  Loads: %d\nQuarantined chunks: %d\nTap diagnostics for details and recovery.".format(
                    java.util.Locale.US, residentMiB, budgetMiB, stats[0], snapshot.second,
                    totalChunkLoads.get(), chunkLoadRetryPolicy.exhaustedCount()
                )
            )
        }
    }
    private fun readBounded(input: InputStream, maxBytes: Int, cancellation: LayerWorkScheduler.CancellationToken? = null): ByteArray? {
        val output = ByteArrayOutputStream(minOf(maxBytes, 64 * 1024))
        val buffer = ByteArray(8192)
        var total = 0
        while (true) {
            cancellation?.throwIfCancelled()
            val count = input.read(buffer)
            if (count < 0) break
            if (count == 0) continue
            if (count > maxBytes - total) return null
            output.write(buffer, 0, count)
            total += count
        }
        return output.toByteArray()
    }
    private fun refreshPanLimits(zoom: Float) {
        if (zoom == panLimitZoom) return
        val limits = NativeBridge.nativeGetCameraPanLimits(nativeHandle, zoom)
        if (limits.size >= 2) {
            panLimitX = limits[0]
            panLimitY = limits[1]
            panLimitZoom = zoom
        }
    }
    private val pendingTapLock=Any()
    private var pendingTapCallback:((Int)->Unit)?=null
    private var pendingTapX=0.0F
    private var pendingTapY=0.0F
    private fun hitTest(x:Float,y:Float):Int=synchronized(stgMap02Lock) {
        val renderer=nativeHandle;val index=stgMap02IndexHandle
        if(renderer!=0L&&index!=0L)NativeBridge.nativeHitTestStgMap02(renderer,index,x,y,visibleChunkIndices) else -1
    }
    fun hitTestAccessible(x: Float, y: Float): Int = hitTest(x, y)

    fun hitTestWhenReady(x:Float,y:Float,callback:(Int)->Unit) {
        val result=hitTest(x,y)
        if(result!=-2){callback(result);return}
        synchronized(pendingTapLock){pendingTapX=x;pendingTapY=y;pendingTapCallback=callback}
        scheduleVisibleChunkLoads(visibleChunkIndices);completePendingTapIfReady()
    }
    private fun completePendingTapIfReady() {
        if(pendingChunkLoads.isNotEmpty())return
        val callback:((Int)->Unit)?;val x:Float;val y:Float
        synchronized(pendingTapLock){callback=pendingTapCallback;x=pendingTapX;y=pendingTapY;pendingTapCallback=null}
        if(callback!=null){val result=hitTest(x,y);callback(if(result==-2)-1 else result)}
    }
    fun visibleProvinceBounds(width: Int, height: Int): IntArray = synchronized(stgMap02Lock) {
        val renderer = nativeHandle
        val index = stgMap02IndexHandle
        if (renderer == 0L || index == 0L || width <= 0 || height <= 0) intArrayOf()
        else NativeBridge.nativeGetVisibleProvinceBounds(renderer, index, visibleChunkIndices)
    }

    fun setSelectedProvince(provinceId: Int) {
        selectedProvinceId = provinceId
        if (nativeHandle != 0L) {
            NativeBridge.nativeSetSelectedProvince(nativeHandle, provinceId)
        }
    }
    fun release() {
        released = true
        layerWorkScheduler.shutdown()
        pendingChunkLoads.clear()
        chunkLoader.shutdownNow()
        synchronized(stgMap02Lock) {
            if (stgMap02IndexHandle != 0L) {
                NativeBridge.nativeDestroyStgMap02Index(stgMap02IndexHandle)
                stgMap02IndexHandle = 0L
            }
        }
        if (nativeHandle != 0L) {
            NativeBridge.nativeAbandonContext(nativeHandle)
            NativeBridge.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
    }
}
