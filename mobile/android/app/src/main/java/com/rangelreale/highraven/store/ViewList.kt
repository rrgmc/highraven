package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.FeedSettings
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import java.io.File
import java.util.UUID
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
 * This device's views, in one file, for whichever collector shows. A tap shows at once and is
 * written after it. What a newer version wrote is never written over when it is not understood, and
 * a file that is no JSON at all is set aside.
 */
class ViewList(
    file: File,
    /** Those of the first start, and of a file that cannot be used. */
    private val first: List<View>,
) {
    private val mutex = Mutex()

    // One that is no object would be lost when it is written again.
    private val kept = KeptFile(file, VERSION) { json ->
        (json["views"] as? JsonArray)?.let { views -> views.isNotEmpty() && views.all { it is JsonObject } } == true
    }
    private val told = MutableStateFlow<Views?>(null)

    /** Null until the file was read. Never without a view, and each has an ID of its own. */
    val state: StateFlow<Views?> = told.asStateFlow()

    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock { told.value = (kept.read()?.let(Views::fromJson) ?: Views(first)).withOwnIds() }
    }

    /** False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(how: (Views) -> Views): Boolean {
        told.update { views -> views?.let(how)?.takeIf { it.views.isNotEmpty() } ?: views }
        // Also when the screen that asked for it goes meanwhile.
        return withContext(NonCancellable + Dispatchers.IO) {
            mutex.withLock { told.value?.let { kept.write(it.toJson()) } == true }
        }
    }

    private fun Views.withOwnIds(): Views {
        val used = mutableSetOf<String>()
        return copy(views = views.map { if (it.id.isNotEmpty() && used.add(it.id)) it else it.copy(id = newId().also(used::add)) })
    }

    companion object {
        private const val VERSION = 1L

        fun newId(): String = UUID.randomUUID().toString()

        /** What needs me first, by status, without what is over (docs/mobile.md, "Views"). */
        fun nowView(name: String): View {
            val settings = SessionListSettings(
                filter = SessionFilter(status = SessionFilter.Field(exclude = listOf(StatusKind.Ended.wire))),
                group = listOf(GroupLevel.Status),
                collapsed = listOf(StatusKind.Finished, StatusKind.Idle).map { "${GroupLevel.Status.wire}=${it.wire}" },
            )
            return View("now", name, View.SESSIONS, settings.toJson())
        }

        fun byProjectView(name: String): View {
            val settings = SessionListSettings(
                filter = SessionFilter(state = SessionFilter.Field(exclude = listOf(SessionState.Ended.wire))),
                group = listOf(GroupLevel.Project),
            )
            return View("by-project", name, View.SESSIONS, settings.toJson())
        }

        fun activityView(name: String) = View("activity", name, View.ACTIVITY, FeedSettings().toJson())
    }
}
