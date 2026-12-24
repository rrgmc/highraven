package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SymbolChoice
import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.convertedLooks
import com.rangelreale.highraven.meaning.jsonObjectOf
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
class LayoutList(
    file: File,
    /** Whether the app has nothing yet from before there were layouts. */
    private val isNew: () -> Boolean = { false },
) {
    private val mutex = Mutex()
    private val kept = KeptFile(file, VERSION) { json ->
        json.long("version") <= VERSION && (json["layouts"] as? JsonArray)?.all { it is JsonObject } == true
    }
    private val told = MutableStateFlow<SessionLayouts?>(null)

    /** Null until the file was read. */
    val state: StateFlow<SessionLayouts?> = told.asStateFlow()

    /** Before the views are read: they are written at the first start, and would then not be new any more. */
    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock {
            val layouts = kept.read()?.let(SessionLayouts::fromJson)
            val startsConverted = layouts == null && kept.isOurs && isNew()
            told.value = when {
                layouts != null -> layouts
                // There were layouts, so the views have theirs already.
                startsConverted || !kept.isOurs -> SessionLayouts().converted()
                else -> SessionLayouts()
            }
            if (startsConverted) write()
        }
    }

    /**
     * Gives the views of an older version the layouts that look as they did ([convertedLooks]), with
     * [inAll] for the whole app. The new layouts are on the disk before it returns the views, which are
     * written next, and then comes [setConverted]. An app that ends in between begins again at the next
     * start, and finds the layouts that it has made. Null when there is nothing to do, or when the
     * layouts could not be written.
     */
    suspend fun convert(views: Views, inAll: SymbolLook, newId: () -> String = ViewList::newId): Views? =
        withContext(NonCancellable + Dispatchers.IO) {
            mutex.withLock {
                val before = told.value
                if (before == null || before.isConverted || !kept.isOurs) return@withLock null
                val made = convertedLooks(views, inAll, before, newId)
                // One that is in the file was converted the last time, and can have been changed since.
                val layouts = if ("default" in before.stored) made.layouts.withDefault(before.defaultId) else made.layouts
                if (!kept.write(layouts.toJson())) return@withLock null
                told.value = layouts
                made.views
            }
        }

    suspend fun setConverted(): Boolean = change { it.converted() }

    private fun write(): Boolean = told.value?.let { kept.write(it.toJson()) } == true

    /** Shows at once. False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(how: (SessionLayouts) -> SessionLayouts): Boolean {
        told.update { it?.let(how) }
        // Also when the screen that asked for it goes meanwhile.
        return withContext(NonCancellable + Dispatchers.IO) { mutex.withLock { write() } }
    }

    companion object {
        private const val VERSION = 1L
    }
}

/** Reads the layouts and the views, and converts those of an older version. Its [settings] had the symbols of the whole app. */
suspend fun loadViews(settings: File, layouts: LayoutList, views: ViewList) {
    layouts.load()
    val symbols = withContext(Dispatchers.IO) { oldSymbols(settings) }
    if (views.load { layouts.convert(it, symbols) }) layouts.setConverted()
}

/** The file stays as it is, for an older version. */
private fun oldSymbols(settings: File): SymbolLook =
    readWhole(settings)?.let(::jsonObjectOf)?.let { SymbolChoice.fromJson(it).over(SymbolLook()) } ?: SymbolLook()
