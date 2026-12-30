package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionLook
import java.io.File
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The file of the layouts. What is written back of it is in SessionLayoutsTest. */
class LayoutListTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file by lazy { File(folder.root, "layouts.json") }

    /** As after a start of the app. */
    private fun loaded() = LayoutList(file).also { runBlocking { it.load() } }
    private val LayoutList.all get() = checkNotNull(state.value)

    @Test
    fun keepsWhatWasChanged() = runBlocking {
        assertNull(LayoutList(file).state.value)
        val list = loaded()
        assertEquals("without a file", SessionLayouts(), list.all)
        assertFalse(file.exists())
        assertTrue(list.change { it.added("a", "Mine", SessionLook(summary = false)).withDefault("a").copy(rows = RowsLook(stripes = false)) })
        assertEquals(list.all.toJson(), loaded().all.toJson())
        assertEquals("Mine" to SessionLook(summary = false), loaded().all.standard.run { name to look })
        assertEquals("who has saved them keeps them", RowsLook(stripes = false), loaded().all.rows)
    }

    @Test
    fun aDamagedOrNewerFileIsLeftAlone() {
        for (text in listOf("{", "[]", "{}", """{"version": 1, "layouts": [1]}""", """{"version": 2, "default": "calm", "layouts": []}""", """{"version": 2, "views": 3}""")) {
            file.writeText(text)
            assertEquals(text, SessionLook(), loaded().all.standard.look)
            assertEquals(text, file.readText())
        }
    }

    @Test
    fun aChangeSetsADamagedFileAsideAndLeavesANewerOne() = runBlocking {
        file.writeText("{")
        assertTrue(loaded().change { it.withDefault("calm") })
        assertEquals("{", File(file.path + ".broken").readText())
        assertEquals("calm", loaded().all.defaultId)

        val newer = """{"version": 2, "layouts": []}"""
        file.writeText(newer)
        val list = loaded()
        assertFalse(list.change { it.withDefault("compact") })
        assertEquals("until the app ends", "compact", list.all.defaultId)
        assertEquals(newer, file.readText())
    }
}
