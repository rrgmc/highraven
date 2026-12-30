package com.rangelreale.highraven.meaning

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SettledTest {
    private fun session(state: SessionState, work: WorkKind? = null) =
        Session("claude:1", state = state, work = work?.let { WorkStatus(it) }).let { it.copy(status = SessionStatus(statusOf(it))) }

    private fun aside(state: SessionState) = session(state).copy(status = SessionStatus(StatusKind.SetAside))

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
            assertFalse(isSettled(kind, session(SessionState.Working).copy(stillAsks = true)))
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
    fun aPullRequestIsSettledOnceItsTroubleIsOver() {
        val kinds = mapOf(
            "ci_failed" to WorkKind.PullBlocked,
            "pr_blocked" to WorkKind.PullBlocked,
            "ready_to_merge" to WorkKind.ReadyToMerge,
            "not_landed" to WorkKind.NotLanded,
        )
        for ((kind, work) in kinds) {
            assertFalse(kind, isSettled(kind, session(SessionState.Finished, work)))
            // Still there beside the work, or behind a question.
            assertFalse(kind, isSettled(kind, session(SessionState.Working, work)))
            assertFalse(kind, isSettled(kind, session(SessionState.NeedsInput)))
            assertFalse(kind, isSettled(kind, session(SessionState.Unknown)))
            assertTrue(kind, isSettled(kind, session(SessionState.Finished, WorkKind.Merged)))
            assertTrue(kind, isSettled(kind, session(SessionState.Finished)))
            assertTrue(kind, isSettled(kind, session(SessionState.Working)))
        }
    }

    /** I put off what it waits for. A pull request has nothing to do with that. */
    @Test
    fun settingAsideSettlesTheWait() {
        val asks = aside(SessionState.NeedsInput)
        for (kind in listOf("needs_input", "may_need_input")) assertTrue(kind, isSettled(kind, asks))
        assertTrue(isSettled("error", aside(SessionState.Error)))
        assertTrue(isSettled("stuck", aside(SessionState.Working).copy(isStuck = true)))
        for (kind in listOf("pr_blocked", "ready_to_merge", "pr_merged")) assertFalse(kind, isSettled(kind, asks))
    }

    /** Its status still says that it needs me, and only its level that this does not count. */
    @Test
    fun aLevelThatLeavesItOutSettlesTheWait() {
        fun held(session: Session, counts: Boolean) = session.copy(attention = SessionAttention("quiet", counts = counts, dimmed = true))
        val waits = mapOf(
            "needs_input" to session(SessionState.NeedsInput),
            "error" to session(SessionState.Error),
            "stuck" to session(SessionState.Working).copy(isStuck = true),
        )
        for ((kind, session) in waits) {
            assertTrue(kind, isSettled(kind, held(session, counts = false)))
            assertFalse(kind, isSettled(kind, held(session, counts = true)))
        }
        assertFalse(isSettled("pr_blocked", held(session(SessionState.Finished, WorkKind.PullBlocked), counts = false)))
    }

    @Test
    fun whatOnlyHappenedStays() {
        for (kind in listOf("turn_finished", "pr_merged", "all_merged", "tag_passed", "pushed", "from_the_future")) {
            assertFalse(kind, isSettled(kind, session(SessionState.Ended)))
        }
    }
}
