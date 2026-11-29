package com.injector.app

import android.os.Bundle
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.nio.ByteBuffer
import java.nio.ByteOrder

class MainActivity : AppCompatActivity() {

    private lateinit var etPid: EditText
    private lateinit var tvStatus: TextView
    private var memFd: Long = -1L

    external fun nativeOpenMem(pid: Int): Long
    external fun nativeRead(fd: Long, addr: Long, buf: ByteArray, offset: Int, len: Int): Boolean
    external fun nativeWrite(fd: Long, addr: Long, buf: ByteArray, offset: Int, len: Int): Boolean
    external fun nativeClose(fd: Long)

    companion object {
        init {
            System.loadLibrary("trainer")
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        etPid = findViewById(R.id.et_pid)
        tvStatus = findViewById(R.id.tv_status)
        val btnInject = findViewById<Button>(R.id.btn_inject)

        btnInject.setOnClickListener {
            val pidStr = etPid.text.toString().trim()
            if (pidStr.isEmpty()) {
                tvStatus.text = "введи PID"
                return@setOnClickListener
            }

            // закрываем старый fd если был
            if (memFd >= 0) {
                nativeClose(memFd)
                memFd = -1L
            }

            tvStatus.text = "открываю /proc/$pidStr/mem..."
            memFd = nativeOpenMem(pidStr.toInt())

            if (memFd < 0) {
                tvStatus.text = "ошибка открытия. проверь root + KernelSU права."
                return@setOnClickListener
            }

            tvStatus.text = "канал открыт. fd=$memFd. готов к чтению/записи."

            // ДЕМОНСТРАЦИЯ: читаем 4 байта по адресу 0x0 (проверка канала)
            // в реальном чите здесь будет pointer chain до HP/координат
            val testBuf = ByteArray(4)
            val ok = nativeRead(memFd, 0L, testBuf, 0, 4)
            if (ok) {
                val hex = testBuf.joinToString(" ") { "%02X".format(it) }
                tvStatus.append("\nтестовое чтение 0x0: $hex")
            } else {
                tvStatus.append("\nчтение 0x0 упало (ожидаемо, адрес не маппен)")
            }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        if (memFd >= 0) {
            nativeClose(memFd)
        }
    }
}
