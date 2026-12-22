package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.io.File
import java.io.IOException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/**
 * This device's views, in one file. A tap shows at once and is written after it. A file that is not
 * understood is never written over, so that a newer version finds its views again.
 */
class ViewList(private val file: File, private val firstName: String) {
    private val mutex = Mutex()
    private var mayWrite = true
    private val told = MutableStateFlow<Views?>(null)

    /** Null until the file was read. Never without a view. */
    val state: StateFlow<Views?> = told.asStateFlow()

    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock {
            val json = readWhole(file)?.let(::jsonObjectOf)
            val views = json?.let(Views::fromJson)?.takeIf { it.views.isNotEmpty() }
            mayWrite = views != null || !file.exists()
            told.value = views ?: Views(listOf(firstView(firstName)))
        }
    }

    /** False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(id: String, how: (SessionListSettings) -> SessionListSettings): Boolean {
        told.update { views ->
            views?.copy(
                views = views.views.map {
                    if (it.id == id) it.copy(settings = how(SessionListSettings.fromJson(it.settings)).toJson()) else it
                },
            )
        }
        return withContext(Dispatchers.IO) {
            mutex.withLock {
                try {
                    if (mayWrite) told.value?.let { writeWhole(file, it.toJson().toString()) }
                    mayWrite
                } catch (_: IOException) {
                    false
                }
            }
        }
    }

    companion object {
        /** The one that the first start makes (docs/mobile.md, "Views"). */
        fun firstView(name: String): View {
            val settings = SessionListSettings(
                filter = SessionFilter(state = SessionFilter.Field(exclude = listOf(SessionState.Ended.wire))),
                group = listOf(GroupLevel.Project),
            )
            return View("by-project", name, View.SESSIONS, settings.toJson())
        }
    }
}
