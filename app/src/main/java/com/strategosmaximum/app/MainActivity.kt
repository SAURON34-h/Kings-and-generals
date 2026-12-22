package com.strategosmaximum.app

import android.app.Activity
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.ViewGroup
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/**
 * Native OpenGL ES surface. Simulation and map geometry remain in C++.
 */
class MainActivity : Activity() {
    private lateinit var mapSurface: GLSurfaceView
    private lateinit var mapRenderer: NativeMapSurfaceRenderer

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
        setContentView(mapSurface)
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
            mapRenderer.release(mapSurface)
        }
        super.onDestroy()
    }
}

private class NativeMapSurfaceRenderer : GLSurfaceView.Renderer {
    private var nativeHandle: Long = 0L

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        if (nativeHandle != 0L) {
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

    fun release(surface: GLSurfaceView) {
        surface.queueEvent {
            if (nativeHandle != 0L) {
                NativeBridge.nativeDestroy(nativeHandle)
                nativeHandle = 0L
            }
        }
    }
}
