import Meaning
import TestSupport
import Testing

/// The same examples as those of Android, in SettledTest.kt.
@Suite struct SettledTests {
    private func session(_ state: SessionState, _ status: StatusKind = .unknown, after: StatusKind? = nil) -> Session {
        changed(Session(id: "claude:1")) {
            $0.state = state
            $0.status = SessionStatus(status)
            $0.statusAfterWork = after.map { SessionStatus($0) }
        }
    }

    @Test(arguments: ["needs_input", "all_merged", "from_the_future"])
    func aSessionThatIsArchivedOrGoneSettlesEverything(_ kind: String) { #expect(isSettled(kind, nil)) }

    @Test(arguments: ["needs_input", "may_need_input"])
    func anAnswerSettlesAQuestion(_ kind: String) {
        #expect(!isSettled(kind, session(.needsInput)))
        // It asked, and goes on without the answer for now.
        #expect(!isSettled(kind, changed(session(.background)) { $0.needs = Needs() }))
        #expect(!isSettled(kind, changed(session(.working)) { $0.stillAsks = true }))
        #expect(isSettled(kind, session(.working)))
        #expect(isSettled(kind, session(.ended)))
    }

    @Test func errorsAndStuckOnes() {
        #expect(!isSettled("error", session(.error)))
        #expect(isSettled("error", session(.working)))
        #expect(!isSettled("stuck", changed(session(.working)) { $0.isStuck = true }))
        #expect(isSettled("stuck", session(.working)))
    }

    @Test(arguments: [
        ("ci_failed", StatusKind.pullBlocked), ("pr_blocked", .pullBlocked), ("ready_to_merge", .readyToMerge),
        ("not_landed", .notLanded),
    ])
    func aPullRequestIsSettledOnceItsTroubleIsNoStatusAnyMore(_ kind: String, _ status: StatusKind) {
        #expect(!isSettled(kind, session(.finished, status)))
        // Still there beside the work, or behind a question.
        #expect(!isSettled(kind, session(.working, .working, after: status)))
        #expect(!isSettled(kind, session(.needsInput, .needsYou)))
        #expect(!isSettled(kind, session(.finished)))
        #expect(isSettled(kind, session(.finished, .merged)))
        #expect(isSettled(kind, session(.working, .working)))
    }

    /// I put off what it waits for. A pull request has nothing to do with that.
    @Test func settingAsideSettlesTheWait() {
        let asks = session(.needsInput, .setAside)
        for kind in ["needs_input", "may_need_input"] { #expect(isSettled(kind, asks)) }
        #expect(isSettled("error", session(.error, .setAside)))
        #expect(isSettled("stuck", changed(session(.working, .setAside)) { $0.isStuck = true }))
        for kind in ["pr_blocked", "ready_to_merge", "pr_merged"] { #expect(!isSettled(kind, asks)) }
    }

    /// Whatever the level is called, by what the collector says that counts.
    @Test func aLevelThatLeavesItOutSettlesTheWait() {
        for (state, kind) in [(SessionState.needsInput, "needs_input"), (.error, "error"), (.working, "stuck")] {
            func one(counts: Bool) -> Session {
                changed(session(state, .needsYou)) {
                    $0.isStuck = kind == "stuck"
                    $0.attention = SessionAttention(level: "later_on", counts: counts)
                }
            }
            #expect(isSettled(kind, one(counts: false)) && !isSettled(kind, one(counts: true)), "\(kind)")
            for other in ["pr_blocked", "ready_to_merge", "turn_finished"] {
                #expect(!isSettled(other, one(counts: false)), "\(other)")
            }
        }
    }

    @Test(arguments: ["pr_merged", "all_merged", "turn_finished", "from_the_future"])
    func whatOnlyHappenedStays(_ kind: String) {
        #expect(!isSettled(kind, session(.ended, .ended)))
        #expect(!isSettled(kind, session(.working, .working)))
    }

    @Test func everyKindHasAHeading() {
        for kind in NoticeText.kinds { #expect(!NoticeText.heading(kind: kind).isEmpty) }
        #expect(!isAboutPulls("needs_input"))
        #expect(isAboutPulls("pr_blocked"))
    }
}
