package com.b3bl1.trainer

import android.app.*
import android.content.Context
import android.content.Intent
import android.graphics.PixelFormat
import android.os.Build
import android.os.IBinder
import android.view.*
import android.widget.FrameLayout
import androidx.core.app.NotificationCompat

class OverlayService : Service() {
    private lateinit var wm: WindowManager
    private var menu: FloatingMenu? = null

    override fun onBind(i: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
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
                (getActivity() as? MainActivity)  // no-op, just start via native
                val act = MainActivity::class.java
                // call nativeStart through the loaded lib
                startNative(h.surface, d.widthPixels, d.heightPixels)
            }
            override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, i: Int) {}
            override fun surfaceDestroyed(h: SurfaceHolder) {}
        })

        menu = FloatingMenu(this, wm).also { it.show() }
    }

    private fun startNative(s: Surface, w: Int, h: Int) {
        try {
            val m = Class.forName("com.b3bl1.trainer.MainActivity")
                .getMethod("nativeStart", Surface::class.java, Int::class.java, Int::class.java)
            val inst = m.declaringClass.getDeclaredConstructor().newInstance()
            m.invoke(inst, s, w, h)
        } catch (e: Exception) { e.printStackTrace() }
    }

    override fun onDestroy() {
        try { Class.forName("com.b3bl1.trainer.MainActivity")
            .getMethod("nativeStop").invoke(null) } catch (_: Exception) {}
        menu?.hide()
        super.onDestroy()
    }
}
