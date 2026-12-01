// language: Kotlin, file: MainActivity.kt, target: Android, package com.b3bl1.trainer
package com.b3bl1.trainer

import android.os.Bundle
import android.util.Log
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {
    external fun nativeReadHP(): String

    private var libReady = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        val status = findViewById<TextView>(R.id.status)
        val btn = findViewById<Button>(R.id.btn_test)

        // load lazily, never in companion-init — a throw here kills the process before UI
        try {
            System.loadLibrary("trainer")
            libReady = true
            status.text = "lib loaded — жми READ HP"
            status.setTextColor(0xFF00FF00.toInt())
            Log.i("SF", "lib loaded ok")
        } catch (e: Throwable) {
            libReady = false
            status.text = "LIB LOAD FAIL:\n${e.javaClass.simpleName}: ${e.message}"
            status.setTextColor(0xFFFF3333.toInt())
            btn.isEnabled = false
            Log.e("SF", "loadLibrary failed", e)
            return
        }

        btn.setOnClickListener {
            if (!libReady) return@setOnClickListener
            try {
                val r = nativeReadHP()
                status.text = r
                status.setTextColor(0xFF00FF00.toInt())
                Log.i("SF", r)
            } catch (e: Throwable) {
                status.text = "NATIVE CRASH:\n${e.javaClass.simpleName}: ${e.message}"
                status.setTextColor(0xFFFF3333.toInt())
                Log.e("SF", "nativeReadHP threw", e)
            }
        }
    }
    // NO companion object init here — that was the launch crash
}
