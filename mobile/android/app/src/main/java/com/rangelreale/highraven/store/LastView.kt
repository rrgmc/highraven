package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.say
import com.rangelreale.highraven.meaning.text
import java.io.File
import java.io.IOException
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/**
 * The view that showed last, where the app opens (docs/mobile.md, "Phone"). It is on disk, as what the
 * system saves of a screen is gone once the user closes the app.
 */
class LastView(private val file: File) {
    /** Null when none is known. It can be the ID of a view that is gone. */
    @Volatile
    var id: String? = null
        private set

    /** Before the views are loaded, for which the tabs wait. */
    fun load() {
        id = readWhole(file)?.let(::jsonObjectOf)?.text("view")?.ifEmpty { null }
    }

    /** On a full disk the app opens on the one before when it starts again. */
    @Synchronized
    fun set(view: String) {
        if (view == id) return
        id = view
        val json = buildJsonObject {
            put("version", JsonPrimitive(1))
            say("view", view)
        }
        try {
            writeWhole(file, json.toString())
        } catch (_: IOException) {
            // Not worth a word.
        }
    }
}
