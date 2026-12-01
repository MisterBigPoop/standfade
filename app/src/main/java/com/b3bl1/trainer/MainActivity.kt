package com.b3bl1.trainer

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.Settings
import android.util.Log
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {
    external fun nativePing(): String

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        val status = findViewById<TextView>(R.id.status)
        val btn = findViewById<Button>(R.id.btn_start)

        try {
            System.loadLibrary("trainer")
            val msg = nativePing()
            status.text = "lib OK: $msg"
            Log.i("SF", "lib loaded: $msg")
        } catch (e: Throwable) {
            status.text = "lib FAIL: ${e.message}"
            Log.e("SF", "lib load failed", e)
            btn.isEnabled = false
            return
        }

        btn.setOnClickListener {
            if (!Settings.canDrawOverlays(this)) {
                startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                    Uri.parse("package:$packageName")))
                return@setOnClickListener
            }
            status.text = "overlay permission granted — next step"
            Log.i("SF", "overlay ok")
        }
    }

    companion object { init { /* lib loaded in onCreate */ } }
}
