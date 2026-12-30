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

    private fun list(file: File = this.file) =
        ViewList(file, listOf(ViewList.nowView("Now"), ViewList.byProjectView("By project"), ViewList.activityView("Activity")))

    private fun loaded() = list().also { runBlocking { it.load() } }

    private val ViewList.first get() = checkNotNull(state.value).views.first()
    private suspend fun ViewList.fold(path: String, id: String = first.id) = change { views ->
        views.changed(id) { it.copy(settings = SessionListSettings.fromJson(it.settings).withCollapsed(path, true).toJson()) }
    }

    private val ViewList.settings get() = SessionListSettings.fromJson(first.settings)

    private val ViewList.all get() = checkNotNull(state.value).views.map { it.name to it.settings }
    private val ViewList.names get() = checkNotNull(state.value).views.map { it.name }

    /** Those of docs/mobile.md, "Views". */
    @Test
    fun theFirstStartMakesThree() = runBlocking {
        val list = list()
        assertNull(list.state.value)
        list.load()
        assertEquals(listOf("Now", "By project", "Activity"), list.names)
        assertEquals(listOf("sessions", "sessions", "activity"), checkNotNull(list.state.value).views.map { it.type })
        assertEquals(listOf("ended"), list.settings.filter.status.exclude)
        assertEquals(listOf(GroupLevel.Status) to listOf("status=finished", "status=idle"), list.settings.group to list.settings.collapsed)
        val settings = SessionListSettings.fromJson(checkNotNull(list.state.value).views[1].settings)
        assertEquals(listOf("ended"), settings.filter.status.exclude)
        assertEquals(listOf(GroupLevel.Project), settings.group)
        assertEquals(true to SessionOrder.LastActivity, settings.needsInputFirst to settings.order)
        for (one in listOf(list.settings, settings)) assertEquals(true to true, one.favoritesFirst to one.heldLast)
        // A list that was kept without them stays as it was.
        assertEquals(false to false, SessionListSettings.fromJson(SessionListSettings().toJson()).run { favoritesFirst to heldLast })
        // Who deletes one does not get it again.
        assertTrue(list.change { it.without(list.first.id) })
        assertEquals(listOf("By project", "Activity"), loaded().names)
    }

    /** Until 1.15 they were written only with the first change. */
    @Test
    fun theViewsOfAnAppThatWasUsedStayAsTheyWere() = runBlocking {
        val before = list().also { it.load(wasUsed = true) }
        assertEquals(false to false, before.settings.favoritesFirst to before.settings.heldLast)
        assertEquals(listOf("ended"), before.settings.filter.status.exclude)
        assertEquals(before.all, loaded().all)
        // Those of a new app are written at once too.
        file.delete()
        val new = loaded().all
        assertEquals(new, list().also { it.load(wasUsed = true) }.all)
    }

    @Test
    fun keepsWhatIsCollapsed() = runBlocking {
        val list = loaded()
        assertTrue(list.fold("project=a"))
        assertEquals(listOf("status=finished", "status=idle", "project=a"), loaded().settings.collapsed)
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
        assertEquals(listOf("status=finished", "status=idle", "project=a"), list.settings.collapsed)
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
            assertEquals(broken, listOf("status=finished", "status=idle", "project=a"), loaded().settings.collapsed)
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
        assertEquals(listOf("status=finished", "status=idle", "project=a"), list.settings.collapsed)
    }
}
