import Meaning
import TestSupport
import Testing

/// The same examples as those of Android, in NoticeMarksTest.kt.
@Suite struct NoticeMarksTests {
    private let now = time("2026-12-25T12:00:00Z")

    private func notice(_ id: Int, _ kind: String, at time: Instant? = nil, of session: String = "claude:1") -> Notice {
        Notice(id: id, kind: kind, time: time ?? now, sessionId: session)
    }

    private func session(_ state: SessionState, _ status: StatusKind = .unknown) -> Session {
        changed(Session(id: "claude:1")) {
            $0.state = state
            $0.status = SessionStatus(status)
        }
    }

    private func marks(_ notices: Notice...) -> NoticeMarks {
        changed(NoticeMarks()) { for notice in notices { $0.add(notice, now: now) } }
    }

    private func shown(_ marks: NoticeMarks, at time: Instant? = nil, of session: String = "claude:1") -> Int? {
        marks.of(session, now: time ?? now)?.id
    }

    @Test func onlyForAWhile() {
        let marks = marks(notice(1, "needs_input"))
        #expect(shown(marks) == 1 && shown(marks, of: "claude:2") == nil)
        #expect(shown(marks, at: Instant(milliseconds: now.milliseconds + NoticeMarks.shown - 1)) == 1)
        #expect(shown(marks, at: Instant(milliseconds: now.milliseconds + NoticeMarks.shown)) == nil)
        // One that is told of late, one without a time, and one of no session.
        let late = notice(2, "error", at: Instant(milliseconds: now.milliseconds - NoticeMarks.shown))
        for one in [late, Notice(id: 2, kind: "error", sessionId: "claude:1"), notice(2, "error", of: "")] {
            #expect(changed(marks) { $0.add(one, now: now) } == marks)
        }
    }

    @Test func anAnswerTakesItAway() {
        var marks = marks(notice(1, "needs_input"))
        marks.look(at: "claude:1", session(.needsInput))
        marks.look(at: "claude:2", session(.working))
        #expect(shown(marks) == 1)
        marks.look(at: "claude:1", session(.working))
        #expect(shown(marks) == nil)
        // The collector lists it again, and the session asks anew.
        marks.take(NoticeList([notice(1, "needs_input")], newest: 1), now: now)
        #expect(shown(marks) == nil)
        marks.add(notice(2, "needs_input"), now: now)
        #expect(shown(marks) == 2)
    }

    @Test func whatOnlyHappenedStaysUntilTheSessionIsHidden() {
        var marks = marks(notice(1, "turn_finished"))
        marks.look(at: ["claude:1": session(.working)])
        #expect(shown(marks) == 1)
        marks.look(at: [:])
        #expect(shown(marks) == nil)
    }

    @Test func oneThatIActedOnGoes() {
        var marks = marks(notice(1, "needs_input"))
        marks.remove([7])
        #expect(shown(marks) == 1)
        marks.remove([1, 7])
        for id in [1, 7] { marks.add(notice(id, "needs_input"), now: now) }
        #expect(shown(marks) == nil)
    }

    /// The app was closed or had no connection, so no stream said so.
    @Test func whatIsListedNoMoreWasHandledMeanwhile() {
        var marks = marks(notice(3, "error"), notice(5, "needs_input", of: "claude:2"))
        marks.take(NoticeList([notice(4, "needs_input")], newest: 4), now: now)
        #expect(shown(marks) == 4)
        // The stream told of it after the list was made.
        #expect(shown(marks, of: "claude:2") == 5)
        marks.remove([4])
        #expect(shown(marks) == nil)
    }

    /// The second question takes the place of the first one, which does not come back.
    @Test func severalOfOneSession() {
        var marks = marks(
            notice(1, "pr_blocked"), notice(2, "may_need_input"), notice(4, "needs_input"), notice(2, "may_need_input"))
        #expect(shown(marks) == 4)
        marks.remove([4])
        #expect(shown(marks) == 1)
    }

    /// Checks that no status tells of say nothing of when they are over.
    @Test func failedChecks() {
        var marks = marks(notice(1, "ci_failed"))
        marks.look(at: "claude:1", session(.finished, .readyToMerge))
        #expect(shown(marks) == 1)
        marks.look(at: "claude:1", session(.finished, .pullBlocked))
        #expect(shown(marks) == 1)
        marks.look(at: "claude:1", session(.finished, .readyToMerge))
        #expect(shown(marks) == nil)
    }
}
