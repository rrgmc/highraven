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
        assertEquals(SessionOrder.NeedsInput, list.settings.order)
        assertFalse(file.exists())
    }

    @Test
    fun keepsWhatIsCollapsed() = runBlocking {
        val list = loaded()
        assertTrue(list.change(list.first.id) { it.withCollapsed("project=a", true) })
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
        list.change("a") { it.withCollapsed("machine=desk", true) }
        val json = checkNotNull(jsonObjectOf(file.readText())).toString()
        for (kept in listOf("\"more\":1", "\"colour\":\"red\"", "\"wide\":true", "\"something\"", "\"x\":1", "machine=desk")) {
            assertTrue(kept, kept in json)
        }
    }

    /** It can be of a newer version, or a broken disk's. */
    @Test
    fun aFileThatIsNotUnderstoodIsNotWrittenOver() = runBlocking {
        file.writeText("hello")
        val list = loaded()
        assertEquals("By project", list.first.name)
        assertFalse(list.change(list.first.id) { it.withCollapsed("project=a", true) })
        assertEquals(listOf("project=a"), list.settings.collapsed)
        assertEquals("hello", file.readText())
    }
}
