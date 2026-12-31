package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.int
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.say
import java.io.File
import java.io.IOException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** The app's own text size, for one who wants more on the screen than the system's leaves (docs/mobile.md, "Text size"). */
class TextSize(private val file: File) {
    private val told = MutableStateFlow<Int?>(null)

    /** In percent, whatever the system's is. Null follows the system. */
    val percent: StateFlow<Int?> = told.asStateFlow()

    /** Before the first screen, which would else show in the other size first. */
    fun load() {
        told.value = readWhole(file)?.let(::jsonObjectOf)?.int("percent")?.takeIf { it in USABLE }
    }

    /** On a full disk it lasts for as long as the app runs. */
    @Synchronized
    fun set(percent: Int?) {
        told.value = percent
        val json = buildJsonObject {
            put("version", JsonPrimitive(1))
            if (percent != null) say("percent", percent)
        }
        try {
            writeWhole(file, json.toString())
        } catch (_: IOException) {
            // No word of it: the activity that would show it is made again.
        }
    }

    companion object {
        /** What one can choose. */
        val CHOICES: List<Int?> = listOf(null, 80, 90, 100, 115, 130, 150)

        /** What a file may say: at most what the system offers itself. */
        private val USABLE = 50..200
    }
}
