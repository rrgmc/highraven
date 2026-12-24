package com.rangelreale.highraven.store

import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class PauseTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file get() = folder.root.resolve("pause.json")
    private val noon = Instant.parse("2026-12-01T12:00:00Z")

    private fun started() = Pause(file).apply { load() }.since.value

    @Test
    fun lastsUntilTheUserEndsIt() {
        assertNull(started())
        val pause = Pause(file)
        assertTrue(pause.set(noon))
        assertEquals(noon, pause.since.value)
        assertEquals("also after a new start", noon, started())
        pause.set(null)
        assertNull(started())
    }

    @Test
    fun aDamagedFileIsNoPause() {
        file.writeText("{\"since\": ")
        assertNull(started())
    }
}
