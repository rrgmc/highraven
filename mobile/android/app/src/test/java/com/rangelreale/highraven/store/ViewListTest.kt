package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionOrder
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

    private fun loaded() = ViewList(file, "By project").also { runBlocking { it.load() } }

    private val ViewList.first get() = checkNotNull(state.value).views.first()
    private suspend fun ViewList.fold(path: String, id: String = first.id) = change { views ->
        views.changed(id) { it.copy(settings = SessionListSettings.fromJson(it.settings).withCollapsed(path, true).toJson()) }
    }

    private val ViewList.settings get() = SessionListSettings.fromJson(first.settings)

    /** The one of docs/mobile.md, "Views". */
    @Test
    fun theFirstStartMakesByProject() {
        val list = ViewList(file, "By project")
        assertNull(list.state.value)
        runBlocking { list.load() }
        assertEquals("By project", list.first.name)
        assertEquals("sessions", list.first.type)
        assertEquals(listOf("ended"), list.settings.filter.state.exclude)
        assertEquals(listOf(GroupLevel.Project), list.settings.group)
        assertEquals(true to SessionOrder.LastActivity, list.settings.needsInputFirst to list.settings.order)
        assertFalse(file.exists())
    }

    /** It stays without the second one when that one is deleted, or when the app is older than it. */
    @Test
    fun onlyANewInstallationHasTheActivityToo() = runBlocking {
        val activity = { ViewList.activityView("Activity") }
        fun started() = ViewList(file, "By project", activity).also { runBlocking { it.load() } }
        assertEquals(listOf("By project" to "sessions", "Activity" to "activity"), started().all)
        // The next start is not the first, and has paired by then.
        assertEquals(listOf("By project" to "sessions", "Activity" to "activity"), loaded().all)
        started().change { views -> views.copy(views = views.views.take(1)) }
        assertEquals(listOf("By project" to "sessions"), started().all)
        file.writeText("no JSON")
        assertEquals(listOf("By project" to "sessions"), started().all)
        assertEquals("no JSON", file.readText())
    }

    private val ViewList.all get() = checkNotNull(state.value).views.map { it.name to it.type }

    @Test
    fun keepsWhatIsCollapsed() = runBlocking {
        val list = loaded()
        assertTrue(list.fold("project=a"))
        assertEquals(listOf("project=a"), loaded().settings.collapsed)
        assertEquals("By project", loaded().first.name)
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
        assertEquals("By project", list.first.name)
        assertFalse(list.fold("project=a"))
        assertEquals(listOf("project=a"), list.settings.collapsed)
        assertEquals(newer, file.readText())
    }

    /** Else no change would ever be stored again. */
    @Test
    fun aBrokenFileIsSetAside() = runBlocking {
        for (broken in listOf("hello", "", "[1]", "{}", """{"version": 1, "views": []}""", """{"version": 1, "views": [1, {"id": "a"}]}""")) {
            file.writeText(broken)
            val list = loaded()
            assertEquals(broken, "By project", list.first.name)
            assertEquals("only looking changes nothing", broken, file.readText())
            assertTrue(broken, list.fold("project=a"))
            assertEquals(broken, listOf("project=a"), loaded().settings.collapsed)
            assertEquals(broken, File(folder.root, "views.json.broken").readText())
        }
    }

    /** The tabs go by their IDs, and two alike would end the app. */
    @Test
    fun eachViewHasAnIdOfItsOwn() = runBlocking {
        file.writeText("""{"version": 1, "views": [{"id": "a", "name": "1"}, {"id": "a", "name": "2"}, {"name": "3"}, {}]}""")
        val list = loaded()
        val views = checkNotNull(list.state.value).views
        assertEquals(listOf("1", "2", "3", ""), views.map { it.name })
        assertEquals("a", views[0].id)
        assertEquals(4, views.map { it.id }.filter { it.isNotEmpty() }.toSet().size)
        assertTrue(list.change { it.without("a") })
        assertEquals(views.drop(1).map { it.id }, checkNotNull(loaded().state.value).views.map { it.id })
    }

    @Test
    fun theLastViewStays() = runBlocking {
        val list = loaded()
        assertTrue(list.change { it.copy(views = emptyList()) })
        assertEquals("By project", list.first.name)
        assertEquals("By project", loaded().first.name)
    }

    @Test
    fun saysWhenItCannotBeStored() = runBlocking {
        val list = ViewList(File(folder.newFile("not-a-folder"), "views.json"), "By project").also { it.load() }
        assertFalse(list.fold("project=a"))
        assertEquals(listOf("project=a"), list.settings.collapsed)
    }
}
