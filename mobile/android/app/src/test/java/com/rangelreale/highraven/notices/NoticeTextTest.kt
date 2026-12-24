package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.StatusReason
import org.junit.Assert.assertEquals
import org.junit.Test

/** The same examples as those of the desktop, in tests/collector/tst_notices.cpp. */
class NoticeTextTest {
    private val notice = Notice(
        1, "needs_input", null, "claude:1", "Fix the tray icon", "example/shop", "laptop", "Should I merge it?",
    )

    @Test
    fun readsAsOnTheDesktop() {
        assertEquals("Needs input: Fix the tray icon", NoticeText.title(notice))
        assertEquals("Should I merge it? (example/shop, laptop)", NoticeText.body(notice))
        assertEquals("example/shop, laptop", NoticeText.body(notice.copy(question = "")))
        assertEquals("laptop", NoticeText.body(notice.copy(question = "", project = "")))
        assertEquals("Should I merge it?", NoticeText.body(notice.copy(project = "", machine = "")))
        assertEquals("May need input: Fix the tray icon", NoticeText.title(notice.copy(kind = "may_need_input")))
        assertEquals("Needs input: a session", NoticeText.title(notice.copy(title = "")))
        assertEquals("Turn finished: Fix the tray icon", NoticeText.title(notice.copy(kind = "turn_finished")))
    }

    @Test
    fun aKindOfANewerCollectorHasNoHeading() =
        assertEquals("Fix the tray icon", NoticeText.title(notice.copy(kind = "from_the_future")))

    @Test
    fun aStatusSaysWhichPullRequestAndWhy() {
        val status = SessionStatus(StatusKind.PullBlocked, StatusReason.Conflict, "https://github.com/example/shop/pull/8")
        val blocked = notice.copy(kind = "pr_blocked", question = "", status = status)
        assertEquals("PR blocked: Fix the tray icon", NoticeText.title(blocked))
        assertEquals("#8: conflict (example/shop, laptop)", NoticeText.body(blocked))
    }
}
