package com.injector.app

import android.os.Bundle
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {

    private lateinit var etPid: EditText
    private lateinit var tvStatus: TextView

    external fun nativeInject(pid: Int, soPath: String): Int

    companion object {
        init {
            System.loadLibrary("injector")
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
            tvStatus.text = "инжект..."
            
            // libcheat.so лежит в папке нативных библиотек APK
            val cheatPath = applicationInfo.nativeLibraryDir + "/libcheat.so"
            
            val result = nativeInject(pidStr.toInt(), cheatPath)
            tvStatus.text = if (result == 0) "успех" else "ошибка: $result"
        }
    }
}
