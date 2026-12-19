package com.rrgmc.highraven.v0

import android.content.Context
import android.util.Log
import java.io.File
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter

/** One file for the screen and the service, which outlives both. Never a token. */
object ProbeLog {
    private val time = DateTimeFormatter.ofPattern("dd HH:mm:ss.SSS")
    private lateinit var file: File

    @Volatile var listener: ((String) -> Unit)? = null

    fun open(context: Context) {
        file = File(context.filesDir, "log.txt")
    }

    @Synchronized
    fun add(text: String) {
        val line = "${LocalDateTime.now().format(time)}  $text\n"
        file.appendText(line)
        Log.i("V0", text)
        listener?.invoke(line)
    }

    @Synchronized
    fun text(): String = if (file.exists()) file.readText() else ""

    @Synchronized
    fun clear() {
        file.delete()
    }
}
