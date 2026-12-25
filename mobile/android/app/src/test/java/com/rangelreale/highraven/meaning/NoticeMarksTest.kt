package com.rangelreale.highraven.meaning

import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** The same examples as those of the desktop, in tests/ui_data/tst_noticemarks.cpp. */
class NoticeMarksTest {
    private val now = Instant.parse("2026-12-25T12:00:00Z")

    private fun notice(id: Long, kind: String, time: Instant? = now, session: String = "claude:1") = Notice(id, kind, time, session)

    private fun session(state: SessionState, status: StatusKind = StatusKind.Unknown) =
        Session("claude:1", state = state, status = SessionStatus(status))

    private fun marks(vararg notices: Notice) = notices.fold(NoticeMarks()) { all, notice -> all.with(notice, now) }

    private fun NoticeMarks.shown(at: Instant = now, session: String = "claude:1") = of(session, at)?.id

    @Test
    fun onlyForAWhile() {
        val marks = marks(notice(1, "needs_input"))
        assertEquals(1L, marks.shown())
        assertNull(marks.shown(session = "claude:2"))
        val end = now + NoticeMarks.SHOWN
        assertEquals(1L, marks.shown(end.minusMillis(1)))
        assertNull(marks.shown(end))
        // One that is told of late, one without a time, and one of no session.
        for (one in listOf(notice(2, "error", now - NoticeMarks.SHOWN), notice(2, "error", null), notice(2, "error", session = ""))) {
            assertEquals(marks, marks.with(one, now))
        }
    }

    @Test
    fun anAnswerTakesItAway() {
        val marks = marks(notice(1, "needs_input")).lookedAt("claude:1", session(SessionState.NeedsInput))
        assertEquals(1L, marks.shown())
        val works = session(SessionState.Working)
        assertEquals(1L, marks.lookedAt("claude:2", works).shown())
        val over = marks.lookedAt("claude:1", works)
        assertNull(over.shown())
        // The collector lists it again, and the session asks anew.
        assertNull(over.with(NoticeList(listOf(notice(1, "needs_input")), 1), now).shown())
        assertEquals(2L, over.with(notice(2, "needs_input"), now).shown())
    }

    @Test
    fun whatOnlyHappenedStaysUntilTheSessionIsHidden() {
        val marks = marks(notice(1, "turn_finished"))
        assertEquals(1L, marks.lookedAt(mapOf("claude:1" to session(SessionState.Working))).shown())
        assertNull(marks.lookedAt(emptyMap()).shown())
    }

    @Test
    fun oneThatIActedOnGoes() {
        val marks = marks(notice(1, "needs_input"))
        assertEquals(1L, marks.without(setOf(7)).shown())
        val gone = marks.without(setOf(1, 7))
        assertNull(gone.shown())
        for (id in listOf(1L, 7L)) assertNull(gone.with(notice(id, "needs_input"), now).shown())
    }

    /** The app was closed or had no connection, so no stream said so. */
    @Test
    fun whatIsListedNoMoreWasHandledMeanwhile() {
        val marks = marks(notice(3, "error"), notice(5, "needs_input", session = "claude:2"))
        val loaded = marks.with(NoticeList(listOf(notice(4, "needs_input")), 4), now)
        assertEquals(4L, loaded.shown())
        assertNull(loaded.without(setOf(4)).shown())
        // The stream told of it after the list was made.
        assertEquals(5L, loaded.shown(session = "claude:2"))
    }

    /** The second question takes the place of the first one, which does not come back. */
    @Test
    fun severalOfOneSession() {
        val marks = marks(notice(1, "pr_blocked"), notice(2, "may_need_input"), notice(4, "needs_input"), notice(2, "may_need_input"))
        assertEquals(4L, marks.shown())
        assertEquals(1L, marks.without(setOf(4)).shown())
    }

    /** Checks that no status tells of say nothing of when they are over. */
    @Test
    fun failedChecks() {
        val fine = session(SessionState.Finished, StatusKind.ReadyToMerge)
        val untold = marks(notice(1, "ci_failed")).lookedAt("claude:1", fine)
        assertEquals(1L, untold.shown())
        val told = untold.lookedAt("claude:1", session(SessionState.Finished, StatusKind.PullBlocked))
        assertEquals(1L, told.shown())
        assertNull(told.lookedAt("claude:1", fine).shown())
    }
}
