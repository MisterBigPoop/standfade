package com.b3bl1.trainer

import android.app.*
import android.content.Context
import android.content.Intent
import android.graphics.PixelFormat
import android.os.IBinder
import android.util.Log
import android.view.*
import androidx.core.app.NotificationCompat

class OverlayService : Service() {
    private lateinit var wm: WindowManager
    private var menu: FloatingMenu? = null

    external fun nativeStart(s: Surface, w: Int, h: Int): Boolean
    external fun nativeStop()

    override fun onBind(i: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        try {
            System.loadLibrary("trainer")
            Log.i("SF", "lib loaded")
        } catch (e: Throwable) {
            Log.e("SF", "lib load failed", e)
            stopSelf()
            return
        }
        wm = getSystemService(Context.WINDOW_SERVICE) as WindowManager
        val ch = NotificationChannel("sf", "Trainer", NotificationManager.IMPORTANCE_LOW)
        (getSystemService(NOTIFICATION_SERVICE) as NotificationManager).createNotificationChannel(ch)
        val notif = NotificationCompat.Builder(this, "sf")
            .setContentTitle("StandFade Trainer").setSmallIcon(android.R.drawable.ic_menu_view)
            .build()
        startForeground(1, notif)

        val sv = SurfaceView(this)
        sv.holder.setFormat(PixelFormat.TRANSLUCENT)
        sv.setZOrderOnTop(true)
        val lp = WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
            WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE or
            WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT)
        wm.addView(sv, lp)

        sv.holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(h: SurfaceHolder) {
                val d = resources.displayMetrics
                try {
                    val ok = nativeStart(h.surface, d.widthPixels, d.heightPixels)
                    Log.i("SF", "nativeStart=$ok")
                } catch (e: Throwable) {
                    Log.e("SF", "nativeStart crash", e)
                }
            }
            override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, i: Int) {}
            override fun surfaceDestroyed(h: SurfaceHolder) {}
        })

        menu = FloatingMenu(this, wm).also { it.show() }
    }

    override fun onDestroy() {
        try { nativeStop() } catch (_: Exception) {}
        menu?.hide()
        super.onDestroy()
    }

    companion object { init { /* removed - loaded in onCreate */ } }
}
