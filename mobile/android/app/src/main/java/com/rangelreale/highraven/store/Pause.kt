package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.say
import com.rangelreale.highraven.meaning.time
import java.io.File
import java.io.IOException
import java.time.Instant
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/**
 * Whether the user has paused the app: then it asks no collector and shows no notices (docs/mobile.md,
 * "Pause"). It is on disk, as the system ends the app when it likes, and only the user ends a pause.
 */
class Pause(private val file: File) {
    private val told = MutableStateFlow<Instant?>(null)

    /** Null while the app is not paused. */
    val since: StateFlow<Instant?> = told.asStateFlow()

    /** Before the collectors are loaded, for which everything waits that asks one. */
    fun load() {
        told.value = readWhole(file)?.let(::jsonObjectOf)?.time("since")
    }

    /** False when it could not be written: it lasts for as long as the app runs. */
    @Synchronized
    fun set(since: Instant?): Boolean {
        told.value = since
        val json = buildJsonObject {
            put("version", JsonPrimitive(1))
            say("since", since)
        }
        return try {
            writeWhole(file, json.toString())
            true
        } catch (_: IOException) {
            false
        }
    }
}
