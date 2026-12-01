package com.b3bl1.trainer

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.Settings
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {
    external fun nativeFindGamePid(): Int
    external fun nativeStart(surface: android.view.Surface, sw: Int, sh: Int): Boolean
    external fun nativeStop()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        findViewById<android.widget.Button>(R.id.btn_start).setOnClickListener {
            if (!Settings.canDrawOverlays(this)) {
                startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                    Uri.parse("package:$packageName")))
                return@setOnClickListener
            }
            startService(Intent(this, OverlayService::class.java))
            finish()
        }
    }
    companion object { init { System.loadLibrary("trainer") } }
}
