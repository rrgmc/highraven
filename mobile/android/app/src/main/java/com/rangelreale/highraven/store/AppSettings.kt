package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.SymbolChoice
import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.io.File
import java.io.IOException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** What was chosen for the whole app on this device, in one file. Without the file, or with a damaged one, the defaults. */
class AppSettings(private val file: File) {
    private val mutex = Mutex()

    /** As it was read. What only a newer version knows of it is written back. */
    private var stored: JsonObject = NoJson
    private val told = MutableStateFlow(SymbolLook())

    /** Of every list of sessions that has no choice of its own. */
    val symbols: StateFlow<SymbolLook> = told.asStateFlow()

    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock {
            stored = readWhole(file)?.let(::jsonObjectOf) ?: NoJson
            told.value = SymbolChoice.fromJson(stored).over(SymbolLook())
        }
    }

    /** False when it could not be written: it stays for as long as the app runs. */
    suspend fun changeSymbols(how: (SymbolLook) -> SymbolLook): Boolean =
        // Also when the screen that asked for it goes meanwhile.
        withContext(NonCancellable + Dispatchers.IO) {
            mutex.withLock {
                val look = how(told.value)
                told.value = look
                val written = buildJsonObject { SymbolChoice(look.state, look.status).writeTo(this) }
                stored = JsonObject(mapOf("version" to JsonPrimitive(1)) + stored + written)
                try {
                    writeWhole(file, stored.toString())
                    true
                } catch (_: IOException) {
                    false
                }
            }
        }
}
