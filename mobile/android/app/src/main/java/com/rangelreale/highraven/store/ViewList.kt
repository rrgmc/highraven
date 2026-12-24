package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.FeedSettings
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.long
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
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
    private enum class Stored { Good, Broken, NotForUs }

    private val mutex = Mutex()
    private var stored = Stored.Good
    private val told = MutableStateFlow<Views?>(null)

    /** Null until the file was read. Never without a view, and each has an ID of its own. */
    val state: StateFlow<Views?> = told.asStateFlow()

    suspend fun load() = withContext(Dispatchers.IO) {
        mutex.withLock {
            val text = readWhole(file)
            val json = text?.let(::jsonObjectOf)
            val views = json?.takeIf(::isWhole)?.let(Views::fromJson)?.takeIf { it.views.isNotEmpty() }
            stored = when {
                views != null || !file.exists() -> Stored.Good
                text == null || (json != null && json.long("version") > VERSION) -> Stored.NotForUs
                else -> Stored.Broken
            }
            val also = if (file.exists()) null else alsoFirst()
            val getsNow = views != null && views.stored[HAS_NOW] == null
            told.value = when {
                views == null -> Views(listOfNotNull(now, first, also))
                getsNow -> views.copy(views = listOf(now) + views.views)
                else -> views
            }.let { it.copy(stored = JsonObject(it.stored + (HAS_NOW to JsonPrimitive(true)))) }.withOwnIds()
            // The next start is no first one, and would not make them again.
            if (also != null || getsNow) write()
        }
    }

    private fun write(): Boolean = try {
        if (stored == Stored.Broken) {
            Files.move(file.toPath(), File(file.path + ".broken").toPath(), REPLACE_EXISTING)
            stored = Stored.Good
        }
        if (stored == Stored.Good) told.value?.let { writeWhole(file, it.toJson().toString()) }
        stored == Stored.Good
    } catch (_: IOException) {
        false
    }

    /** False when it could not be written: it stays for as long as the app runs. */
    suspend fun change(how: (Views) -> Views): Boolean {
        told.update { views -> views?.let(how)?.takeIf { it.views.isNotEmpty() } ?: views }
        // Also when the screen that asked for it goes meanwhile.
        return withContext(NonCancellable + Dispatchers.IO) { mutex.withLock { write() } }
    }

    // One that is no object would be lost when it is written again.
    private fun isWhole(json: JsonObject) = (json["views"] as? JsonArray)?.all { it is JsonObject } == true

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
