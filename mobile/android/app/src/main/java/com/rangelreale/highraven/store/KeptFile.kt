package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.long
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import kotlinx.serialization.json.JsonObject

/**
 * One JSON file that is never written over when it is not understood: what a newer version wrote is
 * left alone, and one that is damaged is set aside at the first change. Not for two threads at once.
 */
internal class KeptFile(
    private val file: File,
    private val version: Long,
    /** Whether all that is in it would be written back. */
    private val isWhole: (JsonObject) -> Boolean,
) {
    private enum class Stored { Good, Broken, NotForUs }

    private var stored = Stored.Good

    /** Whether there is none, or one of this version that is whole. */
    var isOurs = true
        private set

    /** Null when there is none, or none that can be used. */
    fun read(): JsonObject? {
        val isThere = file.exists()
        val text = readWhole(file)
        val json = text?.let(::jsonObjectOf)
        val whole = json?.takeIf(isWhole)
        val isNewer = json != null && json.long("version") > version
        stored = when {
            whole != null || !isThere -> Stored.Good
            text == null || isNewer -> Stored.NotForUs
            else -> Stored.Broken
        }
        isOurs = stored == Stored.Good && !isNewer
        return whole
    }

    /** False when it could not be written, or must not be. */
    fun write(json: JsonObject): Boolean = try {
        if (stored == Stored.Broken) {
            Files.move(file.toPath(), File(file.path + ".broken").toPath(), REPLACE_EXISTING)
            stored = Stored.Good
        }
        if (stored == Stored.Good) writeWhole(file, json.toString())
        stored == Stored.Good
    } catch (_: IOException) {
        false
    }
}
