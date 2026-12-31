package com.rangelreale.highraven.store

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class TextSizeTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file get() = folder.root.resolve("textsize.json")

    private fun started() = TextSize(file).apply { load() }.percent.value

    @Test
    fun followsTheSystemUntilOneIsChosen() {
        assertNull(started())
        val size = TextSize(file)
        for (percent in TextSize.CHOICES) {
            size.set(percent)
            assertEquals(percent, size.percent.value)
            assertEquals("also after a new start", percent, started())
        }
        size.set(80)
        size.set(null)
        assertNull(started())
    }

    @Test
    fun aFileWithoutAUsableSizeIsTheSystems() {
        for (text in listOf("{\"percent\": ", "{}", """{"percent": 0}""", """{"percent": 5000}""", """{"percent": "large"}""")) {
            file.writeText(text)
            assertNull(text, started())
        }
    }

    @Test
    fun aFullDiskLosesItOnlyWithTheApp() {
        val size = TextSize(folder.newFile("not a folder").resolve("textsize.json"))
        size.set(90)
        assertEquals(90, size.percent.value)
    }
}
