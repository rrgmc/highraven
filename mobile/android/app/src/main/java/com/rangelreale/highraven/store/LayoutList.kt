package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.long
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject

/**
 * This device's session layouts, in one file beside the views. A file that is damaged, or of a newer
 * version, is not written over, and every list then looks as in Full.
 */
class LayoutList(file: File) {
    private val mutex = Mutex()
    private val kept = KeptFile(file, VERSION) { json ->
        json.long("version") <= VERSION && (json["layouts"] as? JsonArray)?.all { it is JsonObject } == true
    }
    private val told = MutableStateFlow<SessionLayouts?>(null)

    /** Null until the file was read. */
    val state: StateFlow<SessionLayouts?> = told.asStateFlow()

    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock { told.value = kept.read()?.let(SessionLayouts::fromJson) ?: SessionLayouts() }
    }

    /** Shows at once. False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(how: (SessionLayouts) -> SessionLayouts): Boolean {
        told.update { it?.let(how) }
        // Also when the screen that asked for it goes meanwhile.
        return withContext(NonCancellable + Dispatchers.IO) {
            mutex.withLock { told.value?.let { kept.write(it.toJson()) } == true }
        }
    }

    companion object {
        private const val VERSION = 1L
    }
}
