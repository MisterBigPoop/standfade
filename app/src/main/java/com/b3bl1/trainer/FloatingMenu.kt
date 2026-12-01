package com.b3bl1.trainer

import android.content.Context
import android.graphics.PixelFormat
import android.view.*
import android.widget.*

class FloatingMenu(private val ctx: Context, private val wm: WindowManager) {
    private var view: View? = null
    private var lp: WindowManager.LayoutParams? = null

    private external fun nativeSetEsp(v: Boolean)
    private external fun nativeSetAim(v: Boolean)
    private external fun nativeSetSilent(v: Boolean)
    private external fun nativeSetFov(v: Float)
    private external fun nativeSetSmooth(v: Float)

    fun show() {
        view = LayoutInflater.from(ctx).inflate(R.layout.menu_overlay, null)
        lp = WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
            WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
            PixelFormat.TRANSLUCENT).apply { gravity = Gravity.TOP or Gravity.START; x = 40; y = 200 }
        wm.addView(view, lp)
        setupDrag(view!!.findViewById(R.id.drag_handle))
        view!!.findViewById<Switch>(R.id.sw_esp).setOnCheckedChangeListener { _, v -> nativeSetEsp(v) }
        view!!.findViewById<Switch>(R.id.sw_aim).setOnCheckedChangeListener { _, v -> nativeSetAim(v) }
        view!!.findViewById<Switch>(R.id.sw_silent).setOnCheckedChangeListener { _, v -> nativeSetSilent(v) }
        view!!.findViewById<SeekBar>(R.id.seek_fov).setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(s: SeekBar?, p: Int, f: Boolean) { nativeSetFov(p.toFloat()) }
            override fun onStartTrackingTouch(s: SeekBar?) {}
            override fun onStopTrackingTouch(s: SeekBar?) {}
        })
        view!!.findViewById<SeekBar>(R.id.seek_smooth).setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(s: SeekBar?, p: Int, f: Boolean) { nativeSetSmooth(p / 100f) }
            override fun onStartTrackingTouch(s: SeekBar?) {}
            override fun onStopTrackingTouch(s: SeekBar?) {}
        })
    }

    fun hide() { view?.let { wm.removeView(it) }; view = null }

    private fun setupDrag(handle: View) {
        var sx = 0; var sy = 0; var tx = 0f; var ty = 0f
        handle.setOnTouchListener { _, e ->
            when (e.action) {
                MotionEvent.ACTION_DOWN -> { sx = lp!!.x; sy = lp!!.y; tx = e.rawX; ty = e.rawY; true }
                MotionEvent.ACTION_MOVE -> {
                    lp!!.x = sx + (e.rawX - tx).toInt(); lp!!.y = sy + (e.rawY - ty).toInt()
                    wm.updateViewLayout(view, lp); true }
                else -> false
            }
        }
    }
}
