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
import kotlinx.serialization.json.JsonPrimitive

/**
 * This device's views, in one file, for whichever collector shows. A tap shows at once and is
 * written after it. What a newer version wrote is never written over when it is not understood, and
 * a file that is no JSON at all is set aside.
 */
class ViewList(
    private val file: File,
    /** The first of all, as [nowView]. One that had views before gets it too, once: later it is a view as any other. */
    private val now: View,
    /** Beside it at the first start, as [byProjectView]. */
    private val first: View,
    /** Of the first start of an installation that has nothing yet. Null for one that had an earlier version. */
    private val alsoFirst: () -> View? = { null },
) {
    private val mutex = Mutex()

    // One that is no object would be lost when it is written again.
    private val kept = KeptFile(file, VERSION) { json ->
        (json["views"] as? JsonArray)?.let { views -> views.isNotEmpty() && views.all { it is JsonObject } } == true
    }
    private val told = MutableStateFlow<Views?>(null)

    /** Null until the file was read. Never without a view, and each has an ID of its own. */
    val state: StateFlow<Views?> = told.asStateFlow()

    /**
     * Nothing shows before [convert] has seen the views, which can give them back changed: see
     * [LayoutList.convert]. It is not asked about a file that is damaged or newer, and null is that it
     * could not. Returns whether what it gave is in the file.
     */
    suspend fun load(convert: suspend (Views) -> Views? = { null }): Boolean = withContext(Dispatchers.IO) {
        mutex.withLock {
            val views = kept.read()?.let(Views::fromJson)
            val also = if (file.exists()) null else alsoFirst()
            val getsNow = views != null && views.stored[HAS_NOW] == null
            val loaded = when {
                views == null -> Views(listOfNotNull(now, first, also))
                getsNow -> views.copy(views = listOf(now) + views.views)
                else -> views
            }.let { it.copy(stored = JsonObject(it.stored + (HAS_NOW to JsonPrimitive(true)))) }.withOwnIds()
            val converted = if (kept.isOurs) convert(loaded) else null
            told.value = converted ?: loaded
            // The next start is no first one, and would not make them again.
            val isChanged = also != null || getsNow || (converted != null && converted != loaded)
            val isKept = !isChanged || write()
            converted != null && isKept
        }
    }

    private fun write(): Boolean = told.value?.let { kept.write(it.toJson()) } == true

    /** False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(how: (Views) -> Views): Boolean {
        told.update { views -> views?.let(how)?.takeIf { it.views.isNotEmpty() } ?: views }
        // Also when the screen that asked for it goes meanwhile.
        return withContext(NonCancellable + Dispatchers.IO) { mutex.withLock { write() } }
    }

    private fun Views.withOwnIds(): Views {
        val used = mutableSetOf<String>()
        return copy(views = views.map { if (it.id.isNotEmpty() && used.add(it.id)) it else it.copy(id = newId().also(used::add)) })
    }

    companion object {
        private const val VERSION = 1L

        /** In the file once [now] was among the views, so that it does not come back after it was deleted. */
        private const val HAS_NOW = "has_now"

        fun newId(): String = UUID.randomUUID().toString()

        /** What needs me first, by status, without what is over (docs/mobile.md, "Views"). */
        fun nowView(name: String): View {
            val settings = SessionListSettings(
                filter = SessionFilter(status = SessionFilter.Field(exclude = listOf(StatusKind.Merged.wire, StatusKind.Ended.wire))),
                group = listOf(GroupLevel.Status),
                collapsed = listOf("${GroupLevel.Status.wire}=${StatusKind.Idle.wire}"),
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
