package com.b3bl1.trainer

import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import org.json.JSONArray

class MainActivity : AppCompatActivity() {

    private lateinit var tvStatus: TextView
    private val handler = Handler(Looper.getMainLooper())
    private var polling = false

    external fun nativeInit(): Boolean
    external fun nativeDeinit()
    external fun nativeGetPlayersJson(): String
    external fun nativeGetStatus(): String

    companion object {
        init { System.loadLibrary("trainer") }
        private const val GAME_PACKAGE = "com.b3bl1.standfade"
        private const val POLL_INTERVAL_MS = 500L
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        tvStatus = findViewById(R.id.tv_status)
        findViewById<Button>(R.id.btn_start).setOnClickListener { launchAndConnect() }
    }

    private fun launchAndConnect() {
        tvStatus.text = ""
        log("запуск $GAME_PACKAGE...")
        val intent = packageManager.getLaunchIntentForPackage(GAME_PACKAGE)
        if (intent == null) { log("✗ игра не найдена"); return }
        try { startActivity(intent); log("✓ жду 15с...") }
        catch (e: Exception) { log("✗ ${e.message}"); return }
        handler.postDelayed({ connect() }, 15000)
    }

    private fun connect() {
        log("подключение к памяти...")
        if (!nativeInit()) {
            log("✗ память недоступна. повтор через 10с...")
            handler.postDelayed({ connect() }, 10000)
            return
        }
        log("✓ память открыта")
        log(nativeGetStatus())
        polling = true
        pollLoop()
    }

    private fun pollLoop() {
        if (!polling) return
        val status = nativeGetStatus()
        val json = nativeGetPlayersJson()
        try {
            val arr = JSONArray(json)
            val sb = StringBuilder()
            sb.appendLine(status)
            sb.appendLine("--- игроки (${arr.length()}) ---")
            for (i in 0 until arr.length()) {
                val p = arr.getJSONObject(i)
                val tag = if (p.getBoolean("local")) "★ Я" else "  враг"
                sb.appendLine("$tag HP=${p.getDouble("hp")} pos=(${p.getDouble("x")}, ${p.getDouble("y")}, ${p.getDouble("z")})")
            }
            tvStatus.text = sb.toString()
        } catch (e: Exception) {
            tvStatus.text = "$status\n$json\nerr: ${e.message}"
        }
        handler.postDelayed({ pollLoop() }, POLL_INTERVAL_MS)
    }

    private fun log(s: String) {
        tvStatus.append(if (tvStatus.text.isNullOrEmpty()) s else "\n$s")
    }

    override fun onDestroy() {
        super.onDestroy()
        polling = false
        nativeDeinit()
    }
}
