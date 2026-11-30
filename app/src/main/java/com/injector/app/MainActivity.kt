package com.injector.app

import android.os.Bundle
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.nio.ByteBuffer
import java.nio.ByteOrder

class MainActivity : AppCompatActivity() {

    private lateinit var tvStatus: TextView
    private var memFd: Long = -1L
    private var baseAddr: Long = 0L
    private var currentPid: Int = -1

    external fun nativeFindPid(packageName: String): Int
    external fun nativeOpenMem(pid: Int): Long
    external fun nativeFindBase(pid: Int, moduleName: String): Long
    external fun nativeRead(fd: Long, addr: Long, buf: ByteArray, offset: Int, len: Int): Boolean
    external fun nativeWrite(fd: Long, addr: Long, buf: ByteArray, offset: Int, len: Int): Boolean
    external fun nativeClose(fd: Long)

    companion object {
        init { System.loadLibrary("trainer") }
        private const val GAME_PACKAGE = "com.axlebolt.standoff2"
        private const val MODULE_NAME = "libil2cpp.so"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        tvStatus = findViewById(R.id.tv_status)
        val btnAutoInject = findViewById<Button>(R.id.btn_auto_inject)

        btnAutoInject.setOnClickListener { runFullPipeline() }
    }

    private fun runFullPipeline() {
        tvStatus.text = ""

        // шаг 1: найти PID
        appendLine("шаг 1: поиск процесса $GAME_PACKAGE...")
        val pid = nativeFindPid(GAME_PACKAGE)
        if (pid <= 0) {
            appendLine("✗ игра не запущена")
            return
        }
        currentPid = pid
        appendLine("✓ PID=$pid")

        // шаг 2: открыть канал памяти
        if (memFd >= 0) { nativeClose(memFd); memFd = -1L }
        appendLine("шаг 2: открытие /proc/$pid/mem...")
        memFd = nativeOpenMem(pid)
        if (memFd < 0) {
            appendLine("✗ не открылся. проверь root + KernelSU права для Injector.")
            return
        }
        appendLine("✓ fd=$memFd")

        // шаг 3: найти базу движка
        appendLine("шаг 3: поиск базы $MODULE_NAME...")
        baseAddr = nativeFindBase(pid, MODULE_NAME)
        if (baseAddr == 0L) {
            appendLine("⚠ модуль не найден (может называться иначе). пробуем libunity.so...")
            baseAddr = nativeFindBase(pid, "libunity.so")
        }
        if (baseAddr == 0L) {
            appendLine("✗ ни один известный модуль не найден. скинь вывод:")
            appendLine("   cat /proc/$pid/maps | grep '\\.so\$'")
            return
        }
        appendLine("✓ base=0x${"%X".format(baseAddr)}")

        // шаг 4: тестовое чтение (безопасный адрес из maps)
        appendLine("шаг 4: тест чтения по базе...")
        val testBuf = ByteArray(8)
        val ok = nativeRead(memFd, baseAddr, testBuf, 0, 8)
        if (ok) {
            val hex = testBuf.joinToString(" ") { "%02X".format(it) }
            appendLine("✓ первые 8 байт модуля: $hex")
            appendLine("")
            appendLine("канал жив. дальше нужны оффсеты до структур игрока.")
        } else {
            appendLine("✗ чтение упало. античит или неверный адрес.")
        }
    }

    private fun appendLine(s: String) {
        tvStatus.append(if (tvStatus.text.isNullOrEmpty()) s else "\n$s")
    }

    override fun onDestroy() {
        super.onDestroy()
        if (memFd >= 0) nativeClose(memFd)
    }
}
