package com.rangelreale.highraven.notices

import com.rangelreale.highraven.fingerprintOf
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.newKey
import java.io.File
import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class NoticeDeskTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val home = fingerprintOf(newKey())
    private val laptop = checkNotNull(Fingerprint.fromText("ab".repeat(32)))
    private val shown = mutableListOf<Long>()
    private val file by lazy { File(folder.root, "notices.json") }

    private fun memory() = NoticeMemory(file).apply { load() }
    private fun desk(memory: NoticeMemory = memory()) = NoticeDesk(memory) { _, notice -> shown += notice.id }

    private fun notice(id: Long, wait: String = "", time: String = "2026-12-01T12:00:00Z") =
        Notice(id, "needs_input", Instant.parse(time), "claude:1", waitEventId = wait)

    @Test
    fun eachWaitShowsOnceWhoeverBringsIt() {
        val desk = desk()
        desk.take(home, notice(7, "wait"))
        desk.take(home, notice(7, "wait"), readTo = "7") // the service, a little later
        desk.take(laptop, notice(90, "wait")) // another collector, of the same wait
        desk.take(home, notice(8, "next"))
        assertEquals(listOf(7L, 8L), shown)
    }

    @Test
    fun aRestartRepeatsNothing() {
        desk().take(home, notice(7, "wait"), readTo = "7")
        desk().take(home, notice(7, "wait"))
        assertEquals(listOf(7L), shown)
        assertEquals("7", memory().readTo(home))
        assertEquals("", memory().readTo(laptop))
    }

    @Test
    fun anIdOfAnotherDatabaseIsAnotherNotice() {
        val desk = desk()
        desk.take(home, notice(1))
        desk.take(home, notice(1))
        desk.take(home, notice(1, time = "2026-12-02T12:00:00Z"))
        assertEquals(2, shown.size)
    }

    @Test
    fun itDoesNotGrowForEver() {
        val desk = desk()
        for (id in 1L..400L) desk.take(home, notice(id, "wait $id"))
        val memory = memory()
        assertFalse(memory.wasShown("wait 100"))
        assertTrue(memory.wasShown("wait 101"))
        assertTrue(memory.wasShown("wait 400"))
    }

    @Test
    fun theServiceIsOffUntilItIsTurnedOnAndStartsAfreshThen() {
        val memory = memory()
        assertFalse(memory.inBackground.value)
        memory.setInBackground(true)
        memory.setReadTo(home, "7")
        memory.setInBackground(true) // changes nothing
        assertTrue(memory().inBackground.value)
        assertEquals("7", memory().readTo(home))
        memory.setInBackground(false)
        assertFalse(memory().inBackground.value)
        assertEquals("", memory().readTo(home))
    }

    @Test
    fun aDamagedFileStartsAfresh() {
        file.writeText("{\"background\": tru")
        assertFalse(memory().inBackground.value)
        file.writeText("""{"background": 1, "shown": "wait", "read": [], "offered": true}""")
        val memory = memory()
        assertFalse(memory.inBackground.value)
        assertEquals("", memory.readTo(home))
        assertTrue(memory.wasOffered)
    }

    @Test
    fun aTapSaysWhichSessionAndNothingOdd() {
        assertEquals(SessionToOpen(home, "claude:1"), SessionToOpen.of(home.text, "claude:1"))
        assertNull(SessionToOpen.of("home", "claude:1"))
        assertNull(SessionToOpen.of(null, "claude:1"))
        assertNull(SessionToOpen.of(home.text, null))
        assertNull(SessionToOpen.of(home.text, ""))
        assertNull(SessionToOpen.of(home.text, "claude:\n1"))
        assertNull(SessionToOpen.of(home.text, "x".repeat(501)))
    }
}
