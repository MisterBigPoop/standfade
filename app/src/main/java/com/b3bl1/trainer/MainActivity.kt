package com.b3bl1.trainer

import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import org.json.JSONArray
import java.io.BufferedReader
import java.io.InputStreamReader
import kotlin.concurrent.thread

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
        private const val POLL_MS = 1000L
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        tvStatus = findViewById(R.id.tv_status)
        findViewById<Button>(R.id.btn_start).setOnClickListener { launchAndConnect() }
    }

    private fun log(s: String) {
        runOnUiThread { tvStatus.append(if (tvStatus.text.isNullOrEmpty()) s else "\n$s") }
    }

    private fun launchAndConnect() {
        tvStatus.text = ""
        log("запрос root...")
        thread {
            val hasRoot = try {
                val p = ProcessBuilder("su","-c","id").redirectErrorStream(true).start()
                val out = BufferedReader(InputStreamReader(p.inputStream)).readText().trim()
                val code = p.waitFor()
                log("root: $out (exit=$code)")
                code == 0 && out.contains("uid=0")
            } catch (e: Exception) { log("✗ su: ${e.message}"); false }

            if (!hasRoot) {
                log("✗ ROOT НЕ ДАН!")
                log("KernelSU Manager → Trainer → разреши root")
                return@thread
            }
            log("✓ root есть")
            runOnUiThread {
                log("запуск игры...")
                val i = packageManager.getLaunchIntentForPackage(GAME_PACKAGE)
                if (i == null) { log("✗ игра не найдена"); return@runOnUiThread }
                try { startActivity(i); log("✓ жду 15с...") }
                catch (e: Exception) { log("✗ ${e.message}"); return@runOnUiThread }
                handler.postDelayed({ connect() }, 15000)
            }
        }
    }

    private fun connect() {
        log("подключение к памяти...")
        if (!nativeInit()) {
            log("✗ память недоступна. повтор 10с...")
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
        val st = nativeGetStatus()
        val js = nativeGetPlayersJson()
        try {
            val arr = JSONArray(js)
            val sb = StringBuilder()
            sb.appendLine(st)
            sb.appendLine("--- игроки (${arr.length()}) ---")
            for (i in 0 until arr.length()) {
                val p = arr.getJSONObject(i)
                val tag = if (p.getBoolean("local")) "★ Я" else "  враг"
                sb.appendLine("$tag HP=${p.getDouble("hp")} pos=(${p.getDouble("x")},${p.getDouble("y")},${p.getDouble("z")})")
            }
            tvStatus.text = sb.toString()
        } catch (e: Exception) { tvStatus.text = "$st\n$js\nerr: ${e.message}" }
        handler.postDelayed({ pollLoop() }, POLL_MS)
    }

    override fun onDestroy() { super.onDestroy(); polling = false; nativeDeinit() }
}
