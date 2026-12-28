package com.rangelreale.highraven.store

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class LastViewTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file get() = folder.root.resolve("look.json")

    private fun started() = LastView(file).apply { load() }.id

    @Test
    fun isThereAfterANewStart() {
        assertNull(started())
        val last = LastView(file)
        last.set("by-project")
        assertEquals("by-project", last.id)
        assertEquals("by-project", started())
        last.set("activity")
        assertEquals("activity", started())
    }

    @Test
    fun aDamagedFileNamesNone() {
        file.writeText("{\"view\": ")
        assertNull(started())
        file.writeText("{\"view\": \"\"}")
        assertNull(started())
    }
}
