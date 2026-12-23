import Board
import Foundation
import Meaning
import Testing

@testable import HighRaven

@Suite struct SessionTextsTests {
    private let moment = Moment(now: SampleBoard.now, zone: .gmt)

    private func session(_ id: String) throws -> Session { try #require(SampleBoard.busy.data.session(id)) }

    private func waiting(_ change: (inout Needs) -> Void) -> Session {
        var session = Session(id: "claude:1")
        session.state = .needsInput
        session.status = SessionStatus(.needsYou)
        var needs = Needs()
        change(&needs)
        session.needs = needs
        return session
    }

    @Test func saysWhatASessionAsks() {
        #expect(Session(id: "a").askText == nil)
        #expect(waiting { $0.message = "Which one?" }.askText == "Which one?")
        let several = waiting {
            $0.message = "Which one?"
            $0.questions = 3
        }
        #expect(several.askText == "Which one? (1 of 3)")
        #expect(waiting { $0.reason = "plan" }.askText == "Plan to approve")
        #expect(waiting { $0.tool = "Bash" }.askText == "It wants to use Bash.")
        #expect(waiting { _ in }.askText == "It does not say for what.")
        var guess = waiting { $0.tool = "Bash" }
        guess.stateConfidence = .inferred
        #expect(guess.askText == "It may wait for a yes to use Bash.")
        var failed = Session(id: "a")
        failed.state = .error
        #expect(failed.askText == "Its last turn failed.")
    }

    @Test func saysWhyACardIsThere() throws {
        #expect(try session("claude:map").cardText(moment) == "Nothing has come from it since 10:58.")
        #expect(try session("claude:search").cardText(moment).hasSuffix("older than a year? (1 of 2)"))
    }

    @Test func saysWhatIsLeftToFinish() throws {
        #expect(try session("claude:invoice").finishText(moment) == "#38 is ready to merge. · 1 h")
        #expect(try session("codex:docs").finishText(moment) == "install-steps has work that is not pushed. · 2 h")
    }

    @Test func saysWhatASessionDoes() throws {
        #expect(try session("claude:tests").workingText(moment) == "1/3 Share the database · 5 min")
        #expect(try session("claude:links").workingText(moment).hasSuffix(" · 16 min"))
        #expect(try session("claude:style").workingText(moment).hasPrefix("#7"))
        #expect(try session("claude:draft").idleText(moment) == "Draft PR · 3 h")
    }

    @Test func explainsAGuess() throws {
        #expect(
            try session("claude:login").guessText(moment)
                == "This is a guess: PreToolUse Bash at 11:56, and nothing after it for 80 s.")
    }

    /// Only the first status says who is waited for.
    @Test func explainsTheSecondStatus() throws {
        let failed = SessionStatus(.pullBlocked, .checksFailed, pull: "https://github.com/a/b/pull/4")
        #expect(
            failed.afterWorkText(beside: SessionStatus(.needsYou))
                == "A check of #4 failed. The session waits for you first.")
        #expect(
            failed.afterWorkText(beside: SessionStatus(.working))
                == "A check of #4 failed. If it is still there a minute after the session stops, it becomes the session’s status.")
        let draft = SessionStatus(.yourTurn, .draft, pull: "https://github.com/a/b/pull/4")
        #expect(draft.afterWorkText(beside: SessionStatus(.working)) == "#4 is a draft.")
        #expect(SessionStatus(.idle).afterWorkText(beside: SessionStatus(.working)) == nil)
    }

    @Test func countsTheChecks() {
        var checks = Checks()
        checks.passed = 6
        checks.skipped = 1
        #expect(checks.counts == ["6 passed", "1 skipped"])
        #expect(checks.brief(polledAt: nil, now: SampleBoard.now) == "6 passed")
        checks.failed = 1
        checks.running = 2
        checks.etaSeconds = 200
        #expect(
            checks.brief(polledAt: SampleBoard.now.adding(seconds: -120), now: SampleBoard.now)
                == "1 failed, 2 running, ~2 min left")
    }

    @Test func saysSinceWhen() {
        #expect(moment.since(nil) == "")
        #expect(moment.since(SampleBoard.now.adding(seconds: -480)) == "since 11:52 · 8 min")
        #expect(moment.since(SampleBoard.now.adding(seconds: -20)) == "since 11:59 · just now")
    }

    @Test func namesTheAccountOnlyWhereThereAreSeveral() throws {
        var session = try session("claude:search")
        session.accountId = "1"
        #expect(session.openText(among: [session]) == "Open in Claude")
        var other = session
        other.accountId = "2"
        other.account = "work@example.com"
        #expect(session.openText(among: [session, other]) == "Open in Claude (me@example.com)")
    }
}
