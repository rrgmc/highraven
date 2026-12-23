package com.rangelreale.highraven.updates

import java.io.File
import java.io.IOException
import java.time.Duration
import java.time.Instant
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.runBlocking
import mockwebserver3.MockResponse
import mockwebserver3.MockWebServer
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class UpdatesTest {
    @get:Rule
    val folder = TemporaryFolder()

    private var now = Instant.parse("2026-12-23T10:00:00Z")
    private var asked = 0
    private var latest: String? = "1.4.0"

    /** One process of the app. Everything happens at once in it. */
    private fun started(current: String = "1.3.0", file: File = File(folder.root, "updates.json")) = Updates(
        CoroutineScope(Dispatchers.Unconfined), file, current, { now }, Dispatchers.Unconfined,
    ) {
        asked++
        val version = latest ?: throw IOException("No network")
        """{"schema": 1, "version": "$version", "url": "https://example.com/r", "notes": "- New"}"""
    }

    private fun Updates.opened() = state.also { appOpened() }.value

    @Test
    fun tellsOnceOfANewerVersion() {
        val first = started()
        assertEquals(UpdateState("1.3.0", release = Release("1.4.0", "• New", "https://example.com/r"), isNews = true), first.opened())
        // The system ended the app before the notice was seen: it is known without asking again.
        assertTrue(started().opened().isNews)
        assertEquals(1, asked)
        first.dismiss()
        assertFalse(first.state.value.isNews)
        val later = started().opened()
        assertFalse(later.isNews)
        assertEquals("1.4.0", later.release?.version) // still in the settings

        now += Duration.ofDays(1)
        latest = "1.5.0"
        assertTrue(started().opened().isNews)
        assertNull(started("1.5.0").opened().release) // it was installed
    }

    @Test
    fun asksOnceADay() {
        latest = "1.3.0"
        val app = started()
        repeat(3) { app.appOpened() }
        assertEquals(1, asked)
        assertNull(app.state.value.release)
        assertEquals(Answer.None, app.state.value.answer)
        now += Duration.ofDays(1)
        app.appOpened()
        assertEquals(2, asked)
    }

    @Test
    fun isSilentWithoutANetwork() {
        latest = null
        val app = started()
        repeat(2) { app.appOpened() }
        assertEquals(1, asked)
        assertEquals(UpdateState("1.3.0"), app.state.value)
        app.checkNow()
        assertEquals(Answer.Failed, app.state.value.answer)
    }

    @Test
    fun canBeTurnedOff() {
        started().setOn(false)
        val app = started()
        assertFalse(app.opened().isOn)
        assertEquals(0, asked)
        app.checkNow()
        assertEquals("1.4.0", app.state.value.release?.version)
        latest = "1.3.0"
        app.checkNow()
        assertEquals(Answer.Latest, app.state.value.answer)
    }

    @Test
    fun aBuildWithoutAVersionDoesNotAsk() {
        started(Updates.UNVERSIONED).appOpened()
        assertEquals(0, asked)
    }

    @Test
    fun worksWithoutADisk() {
        val app = started(file = File(folder.newFile("not a folder"), "updates.json"))
        assertTrue(app.opened().isNews)
        app.dismiss()
        assertFalse(app.state.value.isNews)
    }

    @Test
    fun theRequest() = runBlocking {
        MockWebServer().use { server ->
            server.start()
            val source = ManifestSource("1.3.0", server.url("/latest/update.json").toString())
            server.enqueue(MockResponse(code = 302, headers = okhttp3.Headers.headersOf("Location", "/cdn/update.json")))
            server.enqueue(MockResponse(body = "{}"))
            assertEquals("{}", source.fetch())
            assertEquals("highraven/1.3.0", server.takeRequest().headers["User-Agent"])
            assertEquals("/cdn/update.json", server.takeRequest().target)

            server.enqueue(MockResponse(code = 404))
            assertThrows(IOException::class.java) { runBlocking { source.fetch() } }
            server.enqueue(MockResponse(body = "x".repeat(1024 * 1024 + 1)))
            assertThrows(IOException::class.java) { runBlocking { source.fetch() } }

            // One that never answers.
            val quick = ManifestSource("1.3.0", server.url("/").toString(), 50.milliseconds)
            assertThrows(IOException::class.java) { runBlocking { quick.fetch() } }
        }
        Unit
    }
}
