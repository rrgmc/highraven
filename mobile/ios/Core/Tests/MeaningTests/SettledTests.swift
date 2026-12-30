import Meaning
import TestSupport
import Testing

/// The same examples as those of Android, in SettledTest.kt.
@Suite struct SettledTests {
    private func session(_ state: SessionState, _ work: WorkKind? = nil) -> Session {
        // The status that it has when the collector says none.
        changed(Session(json: ["id": .text("claude:1"), "state": .text(state.rawValue)])) {
            $0.work = work.map { WorkStatus($0) }
        }
    }

    private func aside(_ state: SessionState) -> Session {
        changed(session(state)) { $0.status = SessionStatus(.setAside) }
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
        ("ci_failed", WorkKind.pullBlocked), ("pr_blocked", .pullBlocked), ("ready_to_merge", .readyToMerge),
        ("not_landed", .notLanded),
    ])
    func aPullRequestIsSettledOnceItsTroubleIsOver(_ kind: String, _ work: WorkKind) {
        #expect(!isSettled(kind, session(.finished, work)))
        // Still there beside the work, or behind a question.
        #expect(!isSettled(kind, session(.working, work)))
        #expect(!isSettled(kind, session(.needsInput)))
        #expect(!isSettled(kind, session(.unknown)))
        #expect(isSettled(kind, session(.finished)))
        #expect(isSettled(kind, session(.finished, .merged)))
        #expect(isSettled(kind, session(.working)))
    }

    /// I put off what it waits for. A pull request has nothing to do with that.
    @Test func settingAsideSettlesTheWait() {
        let asks = aside(.needsInput)
        for kind in ["needs_input", "may_need_input"] { #expect(isSettled(kind, asks)) }
        #expect(isSettled("error", aside(.error)))
        #expect(isSettled("stuck", changed(aside(.working)) { $0.isStuck = true }))
        for kind in ["pr_blocked", "ready_to_merge", "pr_merged"] { #expect(!isSettled(kind, asks)) }
    }

    /// Whatever the level is called, by what the collector says that counts.
    @Test func aLevelThatLeavesItOutSettlesTheWait() {
        for (state, kind) in [(SessionState.needsInput, "needs_input"), (.error, "error"), (.working, "stuck")] {
            func one(counts: Bool) -> Session {
                changed(session(state)) {
                    $0.isStuck = kind == "stuck"
                    $0.attention = SessionAttention(level: "later_on", counts: counts)
                }
            }
            #expect(isSettled(kind, one(counts: false)) && !isSettled(kind, one(counts: true)), "\(kind)")
            #expect(!isSettled("turn_finished", one(counts: false)))
            for (other, work) in [("pr_blocked", WorkKind.pullBlocked), ("ready_to_merge", .readyToMerge)] {
                #expect(!isSettled(other, changed(one(counts: false)) { $0.work = WorkStatus(work) }), "\(other)")
            }
        }
    }

    @Test(arguments: ["pr_merged", "all_merged", "tag_passed", "pushed", "turn_finished", "from_the_future"])
    func whatOnlyHappenedStays(_ kind: String) {
        #expect(!isSettled(kind, session(.ended)))
        #expect(!isSettled(kind, session(.working)))
    }

    @Test func everyKindHasAHeading() {
        for kind in NoticeText.kinds { #expect(!NoticeText.heading(kind: kind).isEmpty) }
        #expect(!isAboutPulls("needs_input"))
        #expect(isAboutPulls("pr_blocked"))
    }
}
