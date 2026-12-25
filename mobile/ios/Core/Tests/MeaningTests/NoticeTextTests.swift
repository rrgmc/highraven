import Foundation
import Meaning
import TestSupport
import Testing

/// The same examples as those of the desktop, in tests/collector/tst_notices.cpp.
@Suite struct NoticeTextTests {
    private let notice = changed(Notice(id: 1, kind: "needs_input", sessionId: "claude:1")) {
        $0.title = "Fix the tray icon"
        $0.project = "example/shop"
        $0.machine = "laptop"
        $0.question = "Should I merge it?"
    }

    private func title(_ change: (inout Notice) -> Void) -> String { NoticeText.title(changed(notice, change)) }
    private func body(_ change: (inout Notice) -> Void) -> String { NoticeText.body(changed(notice, change)) }

    @Test func readsAsOnTheDesktop() {
        #expect(NoticeText.title(notice) == "Needs input: Fix the tray icon")
        #expect(NoticeText.body(notice) == "Should I merge it? (example/shop, laptop)")
        #expect(body { $0.question = "" } == "example/shop, laptop")
        #expect(body { ($0.question, $0.project) = ("", "") } == "laptop")
        #expect(body { ($0.project, $0.machine) = ("", "") } == "Should I merge it?")
        #expect(title { $0.kind = "may_need_input" } == "May need input: Fix the tray icon")
        #expect(title { $0.title = "" } == "Needs input: a session")
    }

    /// Of a session with a level that waits for it.
    @Test func aFinishedTurnIsSaid() {
        #expect(title { ($0.kind, $0.question) = ("turn_finished", "") } == "Turn finished: Fix the tray icon")
        #expect(body { ($0.kind, $0.question) = ("turn_finished", "") } == "example/shop, laptop")
        #expect(NoticeText.state(kind: "turn_finished") == "Turn finished")
        let line = Activity(json: json(#"{"kind": "notice", "detail": "turn_finished", "state": "finished"}"#))
        #expect(Texts.activity(line, in: .gmt) == "Notified: turn finished")
        #expect(Texts.feed(line, worked: nil, in: .gmt) == "Notified: turn finished")
    }

    @Test func aKindOfANewerCollectorHasNoHeading() {
        #expect(title { $0.kind = "from_the_future" } == "Fix the tray icon")
    }

    @Test func aStatusSaysWhichPullRequestAndWhy() {
        let blocked = changed(notice) {
            $0.kind = "pr_blocked"
            $0.question = ""
            $0.status = SessionStatus(.pullBlocked, .conflict, pull: "https://github.com/example/shop/pull/8")
        }
        #expect(NoticeText.title(blocked) == "PR blocked: Fix the tray icon")
        #expect(NoticeText.body(blocked) == "#8: conflict (example/shop, laptop)")
    }
}
