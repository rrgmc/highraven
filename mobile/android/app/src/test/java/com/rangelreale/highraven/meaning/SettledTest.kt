package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Needs
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SettledTest {
    private fun session(state: SessionState, status: StatusKind = StatusKind.Unknown, after: StatusKind? = null) =
        Session("claude:1", state = state, status = SessionStatus(status), statusAfterWork = after?.let { SessionStatus(it) })

    @Test
    fun aSessionThatIsArchivedOrGoneSettlesEverything() {
        for (kind in listOf("needs_input", "all_merged", "from_the_future")) assertTrue(kind, isSettled(kind, null))
    }

    @Test
    fun anAnswerSettlesAQuestion() {
        for (kind in listOf("needs_input", "may_need_input")) {
            assertFalse(isSettled(kind, session(SessionState.NeedsInput)))
            // It asked, and goes on without the answer for now.
            assertFalse(isSettled(kind, session(SessionState.Background).copy(needs = Needs())))
            assertTrue(isSettled(kind, session(SessionState.Working)))
            assertTrue(isSettled(kind, session(SessionState.Ended)))
        }
    }

    @Test
    fun errorsAndStuckOnes() {
        assertFalse(isSettled("error", session(SessionState.Error)))
        assertTrue(isSettled("error", session(SessionState.Working)))
        assertFalse(isSettled("stuck", session(SessionState.Working).copy(isStuck = true)))
        assertTrue(isSettled("stuck", session(SessionState.Working)))
    }

    @Test
    fun aPullRequestIsSettledOnceItsTroubleIsNoStatusAnyMore() {
        val kinds = mapOf(
            "ci_failed" to StatusKind.PullBlocked,
            "pr_blocked" to StatusKind.PullBlocked,
            "ready_to_merge" to StatusKind.ReadyToMerge,
            "not_landed" to StatusKind.NotLanded,
        )
        for ((kind, status) in kinds) {
            assertFalse(kind, isSettled(kind, session(SessionState.Finished, status)))
            // Still there beside the work, or behind a question.
            assertFalse(kind, isSettled(kind, session(SessionState.Working, StatusKind.Working, status)))
            assertFalse(kind, isSettled(kind, session(SessionState.NeedsInput, StatusKind.NeedsYou)))
            assertFalse(kind, isSettled(kind, session(SessionState.Finished)))
            assertTrue(kind, isSettled(kind, session(SessionState.Finished, StatusKind.Merged)))
            assertTrue(kind, isSettled(kind, session(SessionState.Working, StatusKind.Working)))
        }
    }

    /** I put off what it waits for. A pull request has nothing to do with that. */
    @Test
    fun settingAsideSettlesTheWait() {
        val asks = session(SessionState.NeedsInput, StatusKind.SetAside)
        for (kind in listOf("needs_input", "may_need_input")) assertTrue(kind, isSettled(kind, asks))
        assertTrue(isSettled("error", session(SessionState.Error, StatusKind.SetAside)))
        assertTrue(isSettled("stuck", session(SessionState.Working, StatusKind.SetAside).copy(isStuck = true)))
        for (kind in listOf("pr_blocked", "ready_to_merge", "pr_merged")) assertFalse(kind, isSettled(kind, asks))
    }

    /** Its status still says that it needs me, and only its level that this does not count. */
    @Test
    fun aLevelThatLeavesItOutSettlesTheWait() {
        fun held(session: Session, counts: Boolean) = session.copy(attention = SessionAttention("quiet", counts = counts, dimmed = true))
        val waits = mapOf(
            "needs_input" to session(SessionState.NeedsInput, StatusKind.NeedsYou),
            "error" to session(SessionState.Error, StatusKind.NeedsYou),
            "stuck" to session(SessionState.Working, StatusKind.Working).copy(isStuck = true),
        )
        for ((kind, session) in waits) {
            assertTrue(kind, isSettled(kind, held(session, counts = false)))
            assertFalse(kind, isSettled(kind, held(session, counts = true)))
        }
        assertFalse(isSettled("pr_blocked", held(session(SessionState.Finished, StatusKind.PullBlocked), counts = false)))
    }

    @Test
    fun whatOnlyHappenedStays() {
        for (kind in listOf("turn_finished", "pr_merged", "all_merged", "from_the_future")) {
            assertFalse(kind, isSettled(kind, session(SessionState.Ended, StatusKind.Ended)))
        }
    }

    @Test
    fun thePermissionIsAskedForUntilTheSystemAsksNoMore() {
        assertEquals(NoticePermission.CanAsk, noticePermission(isAllowed = false, wasRefused = false, mayExplain = false))
        assertEquals(NoticePermission.CanAsk, noticePermission(isAllowed = false, wasRefused = true, mayExplain = true))
        assertEquals(NoticePermission.Refused, noticePermission(isAllowed = false, wasRefused = true, mayExplain = false))
        assertEquals(NoticePermission.Allowed, noticePermission(isAllowed = true, wasRefused = true, mayExplain = false))
    }
}
