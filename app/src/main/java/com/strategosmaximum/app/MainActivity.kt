package com.strategosmaximum.app

import android.app.Activity
import android.os.Bundle
import android.widget.TextView

/**
 * Minimal application shell used to verify Android and NDK integration.
 */
class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val status = TextView(this).apply {
            text = buildString {
                appendLine("Strategos Maximum")
                appendLine()
                appendLine("Native engine connected.")
                append(NativeBridge.engineVersion())
            }
            textSize = 18f
            setPadding(32, 48, 32, 32)
        }

        setContentView(status)
    }
}
