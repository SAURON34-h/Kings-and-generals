package com.strategosmaximum.app

import android.content.Context
import android.view.accessibility.AccessibilityManager
import android.graphics.Rect
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.opengl.GLSurfaceView
import androidx.core.view.ViewCompat
import androidx.core.view.accessibility.AccessibilityNodeInfoCompat
import androidx.customview.widget.ExploreByTouchHelper

/**
 * Exposes visible Province fragments as virtual accessibility children.
 *
 * Bounds are supplied by the native renderer from the same cached geometry
 * used for drawing and hit testing. Province IDs remain stable across viewport
 * refreshes; off-screen or not-yet-loaded provinces are not exposed.
 */
internal class AccessibleMapSurface(context: Context) : GLSurfaceView(context) {
    private var boundsProvider: (() -> IntArray)? = null
    private val accessibilityManager =
        context.getSystemService(Context.ACCESSIBILITY_SERVICE) as AccessibilityManager
    private var selectionAction: ((Int) -> Unit)? = null
    private var hitTestProvider: ((Float, Float) -> Int)? = null
    @Volatile private var cachedBounds: IntArray = intArrayOf()

    private val provinceHelper = object : ExploreByTouchHelper(this) {
        private fun bounds(): IntArray = cachedBounds

        override fun getVirtualViewAt(x: Float, y: Float): Int {
            // Resolve touch exploration against the exact cached polygon geometry;
            // rectangular node bounds are only the accessibility focus targets.
            val provinceId = hitTestProvider?.invoke(x, y) ?: -1
            return if (provinceId >= 0) provinceId + 1 else INVALID_ID
        }

        override fun getVisibleVirtualViews(virtualViewIds: MutableList<Int>) {
            val values = bounds()
            var index = 0
            while (index + 4 < values.size) {
                virtualViewIds.add(values[index] + 1)
                index += 5
            }
        }

        override fun onPopulateEventForVirtualView(
            virtualViewId: Int,
            event: android.view.accessibility.AccessibilityEvent
        ) {
            event.contentDescription = "Province ${virtualViewId - 1}"
        }

        override fun onPopulateNodeForVirtualView(
            virtualViewId: Int,
            node: AccessibilityNodeInfoCompat
        ) {
            val provinceId = virtualViewId - 1
            val values = bounds()
            var index = 0
            var found = false
            while (index + 4 < values.size) {
                if (values[index] == provinceId) {
                    node.setBoundsInParent(Rect(
                        values[index + 1], values[index + 2],
                        values[index + 3], values[index + 4]
                    ))
                    found = true
                    break
                }
                index += 5
            }
            if (!found) {
                node.setBoundsInParent(Rect(0, 0, 1, 1))
            }
            node.className = Button::class.java.name
            node.contentDescription = "Province $provinceId"
            node.isClickable = true
            node.addAction(AccessibilityNodeInfoCompat.ACTION_CLICK)
        }

        override fun onPerformActionForVirtualView(
            virtualViewId: Int,
            action: Int,
            arguments: android.os.Bundle?
        ): Boolean {
            if (action != AccessibilityNodeInfoCompat.ACTION_CLICK) return false
            val provinceId = virtualViewId - 1
            selectionAction?.invoke(provinceId)
            sendEventForVirtualView(
                virtualViewId,
                android.view.accessibility.AccessibilityEvent.TYPE_VIEW_CLICKED
            )
            return true
        }
    }

    init {
        isFocusable = true
        isFocusableInTouchMode = true
        importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_YES
        ViewCompat.setAccessibilityDelegate(this, provinceHelper)
        accessibilityManager.addAccessibilityStateChangeListener { enabled ->
            post {
                cachedBounds = if (enabled) boundsProvider?.invoke() ?: intArrayOf()
                    else intArrayOf()
                provinceHelper.invalidateRoot()
            }
        }
    }

    fun setProvinceBoundsProvider(provider: () -> IntArray) {
        boundsProvider = provider
        refreshProvinceNodes()
    }

    fun setProvinceHitTestProvider(provider: (Float, Float) -> Int) {
        hitTestProvider = provider
    }

    fun setProvinceSelectionAction(action: (Int) -> Unit) {
        selectionAction = action
    }

    fun refreshProvinceNodes() {
        // Native screen-space bounds are relatively expensive and are only
        // needed while an accessibility service is active. Normal pinches and
        // chunk arrivals must not trigger this work on ordinary play sessions.
        if (!accessibilityManager.isEnabled) {
            cachedBounds = intArrayOf()
            return
        }
        post {
            cachedBounds = if (accessibilityManager.isEnabled)
                boundsProvider?.invoke() ?: intArrayOf()
            else intArrayOf()
            provinceHelper.invalidateRoot()
        }
    }

    override fun dispatchHoverEvent(event: MotionEvent): Boolean {
        return provinceHelper.dispatchHoverEvent(event) || super.dispatchHoverEvent(event)
    }

    override fun onFocusChanged(
        gainFocus: Boolean,
        direction: Int,
        previouslyFocusedRect: Rect?
    ) {
        super.onFocusChanged(gainFocus, direction, previouslyFocusedRect)
        provinceHelper.onFocusChanged(gainFocus, direction, previouslyFocusedRect)
    }
}
