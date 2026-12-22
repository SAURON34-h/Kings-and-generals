package com.strategosmaximum.app

import android.app.Activity
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.ViewGroup
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs

/**
 * Native OpenGL ES surface with lightweight pan and pinch-zoom input.
 */
class MainActivity : Activity() {
    private lateinit var mapSurface: GLSurfaceView
    private lateinit var mapRenderer: NativeMapSurfaceRenderer
    private lateinit var scaleDetector: ScaleGestureDetector

    private var cameraZoom = 1.0F
    private var cameraPanX = 0.0F
    private var cameraPanY = 0.0F
    private var lastTouchX = 0.0F
    private var lastTouchY = 0.0F
    private var dragStarted = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        mapRenderer = NativeMapSurfaceRenderer()
        mapSurface = GLSurfaceView(this).apply {
            setEGLContextClientVersion(3)
            setRenderer(mapRenderer)
            renderMode = GLSurfaceView.RENDERMODE_WHEN_DIRTY
            layoutParams = ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            )
        }

        scaleDetector = ScaleGestureDetector(
            this,
            object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
                override fun onScale(detector: ScaleGestureDetector): Boolean {
                    cameraZoom = (cameraZoom * detector.scaleFactor).coerceIn(1.0F, 8.0F)
                    updateCamera()
                    return true
                }
            }
        )

        mapSurface.setOnTouchListener { _, event ->
            scaleDetector.onTouchEvent(event)
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    lastTouchX = event.x
                    lastTouchY = event.y
                    dragStarted = false
                }
                MotionEvent.ACTION_POINTER_DOWN -> {
                    dragStarted = true
                }
                MotionEvent.ACTION_MOVE -> {
                    if (event.pointerCount == 1 && !scaleDetector.isInProgress) {
                        val deltaX = event.x - lastTouchX
                        val deltaY = event.y - lastTouchY
                        if (abs(deltaX) + abs(deltaY) > 1.5F) {
                            dragStarted = true
                        }
                        if (dragStarted) {
                            cameraPanX += deltaX / mapSurface.width * 2.0F
                            cameraPanY -= deltaY / mapSurface.height * 2.0F
                            updateCamera()
                        }
                        lastTouchX = event.x
                        lastTouchY = event.y
                    }
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                    dragStarted = false
                }
            }
            true
        }

        setContentView(mapSurface)
    }

    private fun updateCamera() {
        if (!::mapSurface.isInitialized) return
        val zoom = cameraZoom
        val panX = cameraPanX
        val panY = cameraPanY
        mapSurface.queueEvent {
            mapRenderer.applyCamera(zoom, panX, panY)
        }
        mapSurface.requestRender()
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
        if (::mapSurface.isInitialized) {
            mapRenderer.release()
        }
        super.onDestroy()
    }
}

private class NativeMapSurfaceRenderer : GLSurfaceView.Renderer {
    private var nativeHandle: Long = 0L

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeAbandonContext(nativeHandle)
            NativeBridge.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
        nativeHandle = NativeBridge.nativeCreate()
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeResize(nativeHandle, width, height)
        }
    }

    override fun onDrawFrame(gl: GL10?) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeDraw(nativeHandle)
        }
    }

    fun applyCamera(zoom: Float, panX: Float, panY: Float) {
        if (nativeHandle != 0L) {
            NativeBridge.nativeSetCamera(nativeHandle, zoom, panX, panY)
        }
    }

    fun release() {
        if (nativeHandle != 0L) {
            NativeBridge.nativeAbandonContext(nativeHandle)
            NativeBridge.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
    }
}
