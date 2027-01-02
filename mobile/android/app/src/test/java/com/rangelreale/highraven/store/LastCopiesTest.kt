package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.Account
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.Category
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.ForgeTrouble
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionCasesTest
import com.rangelreale.highraven.meaning.UsageLimit
import com.rangelreale.highraven.meaning.UsageReading
import com.rangelreale.highraven.meaning.UsageTrouble
import com.rangelreale.highraven.meaning.objectOrNull
import com.rangelreale.highraven.sampleAttention
import java.io.File
import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class LastCopiesTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val paired = mutableSetOf(fingerprint("1"))
    private val copies by lazy { LastCopies(File(folder.root, "copies")) { it in paired } }
    private val at = Instant.parse("2026-12-01T12:00:00Z")

    /** Every session of the shared cases comes back as it was. */
    @Test
    fun givesBackTheWholeBoard() {
        val sessions = SessionCasesTest.cases().mapIndexed { index, case ->
            Session.fromJson(checkNotNull(case.input.objectOrNull("session"))).copy(id = "claude:$index")
        }
            .plus(Session("claude:held", attention = SessionAttention("held", "The vendor", at, counts = true, dimmed = true), switches = listOf("endless")))
        assertTrue(sessions.size > 5)
        val data = BoardData(
            sessions,
            Categories(listOf(Category(3, "Client work", "#aa0000"), Category(1, "Büro", "#00aa00")), mapOf("a/b" to 3L)),
            listOf(Account("a1", "claude", "work", listOf(Account.Place("desk", "~/.claude-work")))),
            listOf(ForgeTrouble("github.com", "github", listOf("example"), "rate_limited", at)),
            looks = PillLooks().with(ChosenLook("machine", "desk", PillLook("lucide:monitor"))),
            attention = sampleAttention,
            usage = listOf(
                UsageReading(
                    "claude", "a1", "~/.claude-work", "desk", at,
                    listOf(UsageLimit(300, "", "", 0, at), UsageLimit(0, "Season", "Fable", null, null)), trouble = null,
                ),
                UsageReading("codex", "b2", "", "", at, emptyList(), UsageTrouble.NoPlan),
            ),
            canRename = true,
        )
        copies.write(fingerprint("1"), LastCopy(at, data))
        assertEquals(LastCopy(at, data), copies.read(fingerprint("1")))
        assertNull(copies.read(fingerprint("2")))
    }

    @Test
    fun goesWithItsCollector() {
        copies.write(fingerprint("1"), LastCopy(at, BoardData()))
        paired += fingerprint("2")
        copies.write(fingerprint("2"), LastCopy(at, BoardData()))
        paired -= fingerprint("1")
        copies.sweep()
        assertNull(copies.read(fingerprint("1")))
        assertEquals(1, File(folder.root, "copies").list()?.size)
        // A connection that ends after its collector was removed has nothing to leave behind.
        copies.write(fingerprint("1"), LastCopy(at, BoardData()))
        assertNull(copies.read(fingerprint("1")))
    }

    @Test
    fun aBrokenCopyIsNone() {
        copies.write(fingerprint("1"), LastCopy(at, BoardData()))
        File(folder.root, "copies/${fingerprint("1")}.json").writeText("{\"at\": ")
        assertNull(copies.read(fingerprint("1")))
    }
}
