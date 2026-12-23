package com.rangelreale.highraven.updates

import java.time.Instant
import kotlin.math.sign
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The cases of personal-ai-shared's spec/update-check/vectors that a phone can meet. */
class ReleaseTest {
    private val page = "https://example.com/r"

    @Test
    fun versionsHaveAnOrder() {
        val inOrder = listOf(
            "0.9.0", "1.0.0-1", "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta", "1.0.0-beta.2", "1.0.0-beta.11",
            "1.0.0-rc.1", "1.0.0", "1.0.1", "1.0.10", "1.0.4294967296", "1.9.0", "1.10.0", "2.0.0",
        )
        for ((i, one) in inOrder.withIndex()) {
            for ((j, other) in inOrder.withIndex()) {
                assertEquals("$one and $other", i.compareTo(j), compareVersions(one, other)?.sign)
            }
        }
        assertEquals(0, compareVersions("v1.2.3", "1.2.3"))
        assertEquals(0, compareVersions("1.0.0-rc.1+sha.abc", "1.0.0-rc.1"))
    }

    @Test
    fun whatIsNoVersion() {
        for (odd in listOf("", "dev", "1.2", "1.2.3.4", "01.2.3", "1.2.3-01", "1.2.3-rc..1", "1.2.3-", " 1.2.3", "vv1.2.3", "1.-2.3")) {
            assertNull(odd, compareVersions(odd, "1.0.0"))
            assertNull(odd, compareVersions("1.0.0", odd))
        }
    }

    @Test
    fun theDownloadIsTheApkOrThePage() {
        fun link(assets: String) =
            Manifest.read("""{"schema": 1, "version": "1.3.0", "url": "$page", "assets": $assets}""")?.newerThan("1.2.0")?.link
        assertEquals("https://example.com/a.apk", link("""{"android": {"url": "https://example.com/a.apk"}, "linux": {"url": "$page/l"}}"""))
        assertEquals(page, link("""{"linux-aarch64": {"url": "https://example.com/l"}}"""))
        assertEquals(page, link("""{"android": {"url": "file:///data/a.apk"}}"""))
        assertEquals(page, link("{}"))
    }

    @Test
    fun onlyANewerOneCounts() {
        val manifest = checkNotNull(Manifest.read("""{"schema": 1, "version": "1.3.0", "url": "$page"}"""))
        assertNotNull(manifest.newerThan("1.2.9"))
        assertNotNull(manifest.newerThan("1.3.0-rc.1"))
        for (current in listOf("1.3.0", "1.4.0", "dev")) assertNull(current, manifest.newerThan(current))
    }

    @Test
    fun whatIsNoManifest() {
        val odd = listOf(
            "", "<html>Not Found</html>", "[1]",
            """{"schema": 2, "version": "9.0.0", "url": "$page"}""",
            """{"schema": "1", "version": "9.0.0", "url": "$page"}""",
            """{"version": "9.0.0", "url": "$page"}""",
            """{"schema": 1, "version": "latest", "url": "$page"}""",
            """{"schema": 1, "version": 1, "url": "$page"}""",
            """{"schema": 1, "version": "9.0.0"}""",
            """{"schema": 1, "version": "9.0.0", "url": "/releases"}""",
            """{"schema": 1, "version": "9.0.0", "url": "javascript:alert(1)"}""",
        )
        for (text in odd) assertNull(text, Manifest.read(text))
    }

    @Test
    fun onceADay() {
        val now = Instant.parse("2026-11-28T12:00:00Z")
        assertTrue(isDue(null, now))
        assertFalse(isDue(Instant.parse("2026-11-27T12:00:01Z"), now))
        assertTrue(isDue(Instant.parse("2026-11-27T12:00:00Z"), now))
        assertTrue(isDue(Instant.parse("2027-01-01T00:00:00Z"), now)) // the clock was set back
    }

    @Test
    fun notesWithoutTheirMarks() {
        assertEquals(
            "Added\n\n• File > Settings… has a page, see here.\n• Two",
            plainNotes("### Added\r\n\r\n- **File > Settings…** has `a page`, see [here](https://example.com).\n- Two\n"),
        )
    }
}
