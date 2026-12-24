package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionOrder
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.io.File
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class ViewListTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file by lazy { File(folder.root, "views.json") }

    private fun list(file: File = this.file, alsoFirst: () -> View? = { null }) =
        ViewList(file, ViewList.nowView("Now"), ViewList.byProjectView("By project"), alsoFirst)

    private fun loaded() = list().also { runBlocking { it.load() } }

    private val ViewList.first get() = checkNotNull(state.value).views.first()
    private suspend fun ViewList.fold(path: String, id: String = first.id) = change { views ->
        views.changed(id) { it.copy(settings = SessionListSettings.fromJson(it.settings).withCollapsed(path, true).toJson()) }
    }

    private val ViewList.settings get() = SessionListSettings.fromJson(first.settings)

    /** Those of docs/mobile.md, "Views". */
    @Test
    fun theFirstStartMakesNowAndByProject() {
        val list = list()
        assertNull(list.state.value)
        runBlocking { list.load() }
        assertEquals("Now" to "sessions", list.first.name to list.first.type)
        assertEquals(listOf("merged", "ended"), list.settings.filter.status.exclude)
        assertEquals(listOf(GroupLevel.Status) to listOf("status=idle"), list.settings.group to list.settings.collapsed)
        val second = checkNotNull(list.state.value).views[1]
        assertEquals("By project" to "sessions", second.name to second.type)
        val settings = SessionListSettings.fromJson(second.settings)
        assertEquals(listOf("ended"), settings.filter.state.exclude)
        assertEquals(listOf(GroupLevel.Project), settings.group)
        assertEquals(true to SessionOrder.LastActivity, settings.needsInputFirst to settings.order)
        assertFalse(file.exists())
    }

    /** It took the place of a page of the app. Who deletes it does not get it again. */
    @Test
    fun whoHadViewsBeforeGetsNowOnce() = runBlocking {
        file.writeText("""{"version": 1, "views": [{"id": "a", "name": "Mine", "type": "sessions"}]}""")
        assertEquals(listOf("Now", "Mine"), loaded().all.map { it.first })
        val list = loaded()
        assertEquals(listOf("Now", "Mine"), list.all.map { it.first })
        assertTrue(list.change { it.without(list.first.id) })
        assertEquals(listOf("Mine"), loaded().all.map { it.first })
    }

    /** It stays without the second one when that one is deleted, or when the app is older than it. */
    @Test
    fun onlyANewInstallationHasTheActivityToo() = runBlocking {
        val activity = { ViewList.activityView("Activity") }
        fun started() = list(alsoFirst = activity).also { runBlocking { it.load() } }
        assertEquals(listOf("Now" to "sessions", "By project" to "sessions", "Activity" to "activity"), started().all)
        // The next start is not the first, and has paired by then.
        assertEquals(listOf("Now" to "sessions", "By project" to "sessions", "Activity" to "activity"), loaded().all)
        started().change { views -> views.copy(views = views.views.take(2)) }
        assertEquals(listOf("Now" to "sessions", "By project" to "sessions"), started().all)
        file.writeText("no JSON")
        assertEquals(listOf("Now" to "sessions", "By project" to "sessions"), started().all)
        assertEquals("no JSON", file.readText())
    }

    private val ViewList.all get() = checkNotNull(state.value).views.map { it.name to it.type }

    @Test
    fun keepsWhatIsCollapsed() = runBlocking {
        val list = loaded()
        assertTrue(list.fold("project=a"))
        assertEquals(listOf("status=idle", "project=a"), loaded().settings.collapsed)
        assertEquals("Now", loaded().first.name)
    }

    @Test
    fun keepsWhatOnlyANewerVersionKnows() = runBlocking {
        file.writeText(
            """{"version": 2, "more": 1, "views": [
                 {"id": "a", "name": "Mine", "type": "sessions", "colour": "red", "settings": {"group": ["machine"], "wide": true}},
                 {"id": "b", "name": "Later", "type": "something", "settings": {"x": 1}}]}""",
        )
        val list = loaded()
        list.fold("machine=desk", "a")
        val json = checkNotNull(jsonObjectOf(file.readText())).toString()
        for (kept in listOf("\"more\":1", "\"colour\":\"red\"", "\"wide\":true", "\"something\"", "\"x\":1", "machine=desk")) {
            assertTrue(kept, kept in json)
        }
    }

    /** A newer version finds its views again. */
    @Test
    fun aFileOfANewerVersionThatIsNotUnderstoodIsNotWrittenOver() = runBlocking {
        val newer = """{"version": 3, "tabs": {"a": {"name": "Mine"}}}"""
        file.writeText(newer)
        val list = loaded()
        assertEquals("Now", list.first.name)
        assertFalse(list.fold("project=a"))
        assertEquals(listOf("status=idle", "project=a"), list.settings.collapsed)
        assertEquals(newer, file.readText())
    }

    /** Else no change would ever be stored again. */
    @Test
    fun aBrokenFileIsSetAside() = runBlocking {
        for (broken in listOf("hello", "", "[1]", "{}", """{"version": 1, "views": []}""", """{"version": 1, "views": [1, {"id": "a"}]}""")) {
            file.writeText(broken)
            val list = loaded()
            assertEquals(broken, "Now", list.first.name)
            assertEquals("only looking changes nothing", broken, file.readText())
            assertTrue(broken, list.fold("project=a"))
            assertEquals(broken, listOf("status=idle", "project=a"), loaded().settings.collapsed)
            assertEquals(broken, File(folder.root, "views.json.broken").readText())
        }
    }

    /** The tabs go by their IDs, and two alike would end the app. */
    @Test
    fun eachViewHasAnIdOfItsOwn() = runBlocking {
        file.writeText("""{"version": 1, "views": [{"id": "a", "name": "1"}, {"id": "a", "name": "2"}, {"name": "3"}, {}]}""")
        val list = loaded()
        val views = checkNotNull(list.state.value).views
        assertEquals(listOf("Now", "1", "2", "3", ""), views.map { it.name })
        assertEquals("a", views[1].id)
        assertEquals(5, views.map { it.id }.filter { it.isNotEmpty() }.toSet().size)
        assertTrue(list.change { it.without("a") })
        assertEquals(views.map { it.id } - "a", checkNotNull(loaded().state.value).views.map { it.id })
    }

    @Test
    fun theLastViewStays() = runBlocking {
        val list = loaded()
        assertTrue(list.change { it.copy(views = emptyList()) })
        assertEquals("Now", list.first.name)
        assertEquals("Now", loaded().first.name)
    }

    @Test
    fun saysWhenItCannotBeStored() = runBlocking {
        val list = list(File(folder.newFile("not-a-folder"), "views.json")).also { it.load() }
        assertFalse(list.fold("project=a"))
        assertEquals(listOf("status=idle", "project=a"), list.settings.collapsed)
    }
}
