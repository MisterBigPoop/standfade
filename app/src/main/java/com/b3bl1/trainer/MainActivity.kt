package com.b3bl1.trainer

import android.os.Bundle
import android.util.Log
import android.widget.Button
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {
    external fun nativeReadHP(): String

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        val status = findViewById<TextView>(R.id.status)
        val btn = findViewById<Button>(R.id.btn_test)

        btn.setOnClickListener {
            try {
                val result = nativeReadHP()
                status.text = result
                Log.i("SF", result)
            } catch (e: Throwable) {
                status.text = "CRASH: ${e.message}"
                Log.e("SF", "crash", e)
            }
        }
    }

    companion object {
        init { System.loadLibrary("trainer") }
    }
}
