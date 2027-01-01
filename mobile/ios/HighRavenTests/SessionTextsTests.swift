import Board
import Foundation
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

@Suite struct SessionTextsTests {
    private let moment = Moment(now: SampleBoard.now, zone: .gmt)

    private func session(_ id: String) throws -> Session { try #require(SampleBoard.busy.data.session(id)) }

    private func with(_ session: Session, _ change: (inout Session) -> Void) -> Session {
        var session = session
        change(&session)
        return session
    }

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
        #expect(Session(id: "a").askText(moment) == nil)
        #expect(waiting { $0.message = "Which one?" }.askText(moment) == "Which one?")
        let several = waiting {
            $0.message = "Which one?"
            $0.questions = 3
        }
        #expect(several.askText(moment) == "Which one? (1 of 3)")
        #expect(waiting { $0.reason = "plan" }.askText(moment) == "Plan to approve")
        #expect(waiting { $0.tool = "Bash" }.askText(moment) == "It wants to use Bash.")
        #expect(waiting { _ in }.askText(moment) == "It does not say for what.")
        var guess = waiting { $0.tool = "Bash" }
        guess.stateConfidence = .inferred
        #expect(guess.askText(moment) == "It may wait for a yes to use Bash.")
        var failed = Session(id: "a")
        failed.state = .error
        #expect(failed.askText(moment) == "Its last turn failed.")
    }

    @Test func saysWhyItFailed() throws {
        let limited = try session("claude:export")
        #expect(limited.askText(moment) == "5-hour limit, resets at 13:30")
        let later = Moment(now: SampleBoard.now.adding(seconds: 90 * 60), zone: .gmt)
        #expect(limited.askText(later) == "5-hour limit, over since 13:30")
        var unknown = limited
        unknown.failure?.reason = "tired"
        #expect(unknown.failureText(moment) == nil)
        #expect(unknown.askText(moment) == "Its last turn failed.")
        var working = limited
        working.state = .working
        #expect(working.failureText(moment) == nil)
    }

    /// The row has it as a line of its own, in the place of the summary, as a question has.
    @MainActor
    @Test func aRowSaysWhyItFailed() throws {
        func height(_ session: Session) throws -> Double {
            let row = SessionRow(session: session, list: ListLook(), moment: moment).frame(width: 380)
            return try #require(ImageRenderer(content: row).uiImage).size.height
        }
        let limited = try session("claude:export")
        #expect(try height(limited) > height(with(limited) { $0.failure = nil }) + 10)
        #expect(try height(limited) == height(with(limited) { $0.summary = "The picture has the size of the screen." }))
    }

    @Test func saysSinceWhenNothingCame() throws {
        #expect(try session("claude:map").stuckText(moment) == "Nothing has come from it since 10:58.")
    }

    private func reporting(_ change: (inout SessionProgress) -> Void, minutesAgo: Int = 10) -> Session {
        var session = Session(id: "claude:1")
        session.state = .working
        session.status = SessionStatus(.working)
        session.stateSince = SampleBoard.now.adding(seconds: -180)
        var progress = SessionProgress()
        change(&progress)
        session.progress = progress
        session.progressAt = SampleBoard.now.adding(seconds: -60 * minutesAgo)
        return session
    }

    @Test func saysHowFarItIs() throws {
        let list = try #require(try session("claude:tests").shownProgress(now: moment.now))
        // The bar has the steps, so the words leave out the percentage, but not one of its own.
        #expect(list.text(moment) == "1/3 Share the database · 5 min")
        #expect(list.spoken(moment) == "Progress: 1 of 3 done, Share the database, for 5 min")
        var own = list
        (own.percent, own.isGuess) = (70, true)
        #expect(own.text(moment) == "~70% 1/3 Share the database · 5 min")
        #expect(own.spoken(moment) == "Progress: about 70%, 1 of 3 done, Share the database, for 5 min")
        let report = try #require(try session("claude:links").shownProgress(now: moment.now))
        #expect(report.text(moment) == "~65% 13/20 · ~30 min left · The pages about maps · 10 min")
        #expect(
            report.spoken(moment)
                == "Progress: about 65%, 13 of 20 done, about 30 min left, The pages about maps, reported 10 min ago")
        let bare = try #require(reporting({ $0.percent = 100 }, minutesAgo: 0).shownProgress(now: moment.now))
        #expect(bare.text(moment) == "100% · now")
        #expect(bare.spoken(moment) == "Progress: 100%, reported just now")
        let unknown = try #require(reporting { $0.goal = "Ship it" }.shownProgress(now: moment.now))
        #expect(unknown.text(moment) == "Ship it · 10 min")
        #expect(unknown.spoken(moment) == "Progress: Ship it, reported 10 min ago")
    }

    @Test func thePercentageCanStandApart() throws {
        func parts(_ progress: ShownProgress, hasStep: Bool = true) -> [String?] {
            let parts = progress.markedParts(moment, hasStep: hasStep)
            #expect(parts.rest.runs.contains { $0.font != nil } == (progress.secondsLeft != nil))
            return [parts.share.map { String($0.characters) }, String(parts.rest.characters)]
        }
        var report = try #require(try session("claude:links").shownProgress(now: moment.now))
        #expect(parts(report) == ["~65%", "13/20 · ~30 min left · The pages about maps · 10 min"])
        #expect(parts(report, hasStep: false) == ["~65%", "13/20 · ~30 min left"])
        report.total = 0
        #expect(parts(report, hasStep: false) == ["~65%", "~30 min left"])
        let list = try #require(try session("claude:tests").shownProgress(now: moment.now))
        #expect(parts(list) == [nil, "1/3 Share the database · 5 min"])
    }

    /// The percentage and the time left are what I look for.
    @Test func marksWhatILookFor() throws {
        func marked(_ progress: ShownProgress) -> [String] {
            let text = progress.markedText(moment)
            #expect(String(text.characters) == progress.text(moment))
            return text.runs.filter { $0.font != nil }.map { String(text[$0.range].characters) }
        }
        var report = try #require(try session("claude:links").shownProgress(now: moment.now))
        #expect(marked(report) == ["~65%", "~30 min left"])
        report.isOld = true
        #expect(marked(report) == [])
        #expect(marked(try #require(try session("claude:tests").shownProgress(now: moment.now))) == [])
    }

    /// The gray of the bar is in the words too.
    @Test func saysWhatMayNotBeSoAnyMore() throws {
        var lost = try session("claude:tests")
        lost.compactedAt = SampleBoard.now
        let list = try #require(lost.shownProgress(now: moment.now))
        #expect(list.text(moment) == "1/3 Share the database (out of date?)")
        #expect(list.spoken(moment) == "Progress: 1 of 3 done, Share the database, maybe out of date")
        // Beside a report only the count is old.
        var progress = SessionProgress()
        (progress.percent, progress.now) = (70, "The indexes")
        (lost.progress, lost.progressAt) = (progress, SampleBoard.now.adding(seconds: -10 * 60))
        let both = try #require(lost.shownProgress(now: moment.now))
        #expect(both.text(moment) == "70% 1/3 The indexes · 10 min")
        #expect(
            both.spoken(moment)
                == "Progress: 70%, 1 of 3 done (maybe out of date), The indexes, reported 10 min ago")
        var asked = try session("claude:draft")
        #expect(asked.shownProgress(now: moment.now) == nil) // from hours ago
        asked.progressAt = SampleBoard.now.adding(seconds: -50 * 60)
        asked.myPromptAt = SampleBoard.now.adding(seconds: -10 * 60)
        let report = try #require(asked.shownProgress(now: moment.now))
        #expect(report.text(moment) == "40% 2/5 Read the old headers · 50 min")
        #expect(
            report.spoken(moment)
                == "Progress: 40%, 2 of 5 done, Read the old headers, reported 50 min ago, before your last prompt")
    }

    /// A report can count something else than the steps of the list, which may be out of date.
    @Test func theDetailsHaveOneCountInTheirTitles() throws {
        var session = try session("claude:tests") // with 1 of 3 done
        #expect(session.tasksTitle == "Tasks: 1 of 3 done")
        var progress = SessionProgress()
        (progress.percent, progress.done, progress.total) = (40, 1, 3)
        (session.progress, session.progressAt) = (progress, SampleBoard.now)
        #expect(!session.reportsAnotherCount)
        #expect(session.reportText(moment) == "Reported just now.")
        (progress.done, progress.total) = (5, 5)
        session.progress = progress
        session.compactedAt = SampleBoard.now
        #expect(session.reportsAnotherCount)
        #expect(progress.title() == "Progress: 5 of 5 done")
        #expect(progress.title(hasCount: false) == "Progress")
        #expect(session.reportText(moment) == "Reported just now. It counted 5 of 5 done.")
        #expect(session.tasksTitle == "Tasks: 1 of 3 done, out of date?")
        session.tasks = []
        #expect(!session.reportsAnotherCount)
    }

    /// A long step does not look like a list that nobody keeps.
    @Test func saysWhenTheListWasConfirmed() {
        func text(updated: Int?, confirmed: Int? = nil) -> String? {
            var session = Session(id: "claude:1")
            session.tasksAt = updated.map { SampleBoard.now.adding(seconds: -$0 * 60) }
            session.tasksConfirmedAt = confirmed.map { SampleBoard.now.adding(seconds: -$0 * 60) }
            return session.tasksAgeText(moment)
        }
        #expect(text(updated: nil) == nil)
        #expect(text(updated: 0, confirmed: 0) == "Updated just now.")
        #expect(text(updated: 125) == "Updated 2 h ago.")
        #expect(text(updated: 125, confirmed: 121) == "Updated 2 h ago.")
        #expect(text(updated: 125, confirmed: 53) == "Updated 2 h ago, confirmed 53 min ago.")
        #expect(text(updated: 125, confirmed: 0) == "Updated 2 h ago, confirmed just now.")
    }

    @Test func theDetailsHaveAllThatWasReported() throws {
        let session = try session("claude:links")
        let progress = try #require(session.progress)
        func left(_ seconds: Int) -> ShownProgress { ShownProgress(secondsLeft: seconds) }
        #expect(progress.title() == "Progress: 13 of 20 done")
        #expect(progress.numbers(left: ShownProgress(secondsLeft: nil)).map(\.text) == ["~65%"])
        #expect(progress.numbers(left: left(1800)).map(\.text) == ["~65%", "~30 min left"])
        #expect(progress.numbers(left: left(59)).map(\.spoken) == ["about 65%", "less than a minute left"])
        // The checks say only the least.
        let least = ShownProgress(secondsLeft: 1680, isLeftAtLeast: true)
        #expect(progress.numbers(left: least).map(\.text) == ["~65%", ">28 min left"])
        #expect(progress.numbers(left: least).map(\.spoken) == ["about 65%", "at least 28 min left"])
        // It stays until they end: in the last minute, and once they take longer than the last time.
        let last = ShownProgress(secondsLeft: 30, isLeftAtLeast: true)
        #expect(progress.numbers(left: last).map(\.text) == ["~65%", "<1 min left"])
        #expect(progress.numbers(left: last).map(\.spoken) == ["about 65%", "less than a minute left"])
        for late in [left(0), ShownProgress(secondsLeft: 0, isLeftAtLeast: true)] {
            #expect(progress.numbers(left: late).map(\.text) == ["~65%", "overdue"])
            #expect(progress.numbers(left: late).map(\.spoken) == ["about 65%", "overdue"])
        }
        // There is room to say by how much in full.
        #expect(left(-270).leftText == "+5 min")
        #expect(progress.numbers(left: left(-270)).map(\.text) == ["~65%", "overdue by 5 min"])
        #expect(progress.numbers(left: left(-270)).map(\.isLate) == [false, true])
        // A guess by earlier lists.
        var guess = left(3600)
        guess.secondsLeftFrom = 1200
        #expect(progress.numbers(left: guess).map(\.text) == ["~65%", "~20–60 min left"])
        #expect(progress.numbers(left: guess).map(\.spoken) == ["about 65%", "about 20 to 60 min left"])
        // It is only of the work that follows a wait.
        var waiting = session
        waiting.progress?.etaSeconds = 1800
        waiting.progress?.after = "!123 merges"
        let waits = try #require(waiting.shownProgress(now: moment.now))
        #expect(waits.text(moment).contains("∞ + 30 min left after !123 merges · "))
        #expect(waits.spoken(moment).contains("about 30 min left after !123 merges, "))
        #expect(waits.waitText == "The time left starts after !123 merges.")
        #expect(progress.numbers(left: waits).map(\.text) == ["~65%", "∞ + 30 min left"])
        #expect(left(1800).waitText == nil)
        #expect(
            progress.lines == [
                "Goal: Every link of the guide leads somewhere", "Now: The pages about maps",
                "Next: Mend the links that are left",
            ])
        #expect(session.reportText(moment) == "Reported 10 min ago. The percentage is its own guess. The next report is due in ~5 min.")
        #expect(
            try self.session("claude:draft").reportText(moment)
                == "Reported 3 h ago. It was asked something else since.")
        let bare = reporting({ $0.goal = "Ship it" }, minutesAgo: 0)
        #expect(bare.progress?.title() == "Progress")
        #expect(bare.progress?.lines == ["Goal: Ship it"])
        #expect(bare.reportText(moment) == "Reported just now.")
        // One that comes late, and one that was left out.
        #expect(
            reporting({ $0.everySeconds = 540 }).reportText(moment) == "Reported 10 min ago. The next report is due.")
        #expect(reporting({ $0.everySeconds = 300 }).reportText(moment) == "Reported 10 min ago.")
        let ends = SampleBoard.now.adding(seconds: 3600)
        #expect(
            reporting({ ($0.everySeconds, $0.until) = (900, ends) }).reportText(moment)
                == "Reported 10 min ago. The next report is due in ~5 min. The reports end at \(moment.text(ends)).")
        var summarized = Session(id: "claude:1")
        (summarized.summary, summarized.summaryAt) = ("It works", SampleBoard.now.adding(seconds: -600))
        #expect(summarized.nextSummaryText(moment) == nil)
        (summarized.summaryEverySeconds, summarized.summaryUntil) = (900, ends)
        #expect(
            summarized.nextSummaryText(moment)
                == "The next summary is due in ~5 min. The summaries end at \(moment.text(ends)).")
    }

    @Test func explainsAGuess() throws {
        #expect(
            try session("claude:login").guessText(moment)
                == "This is a guess: PreToolUse Bash at 11:56, and nothing after it for 80 s.")
    }

    @Test func explainsWhatIsLeftOfTheWork() {
        let failed = WorkStatus(.pullBlocked, .checksFailed, pull: "https://github.com/a/b/pull/4")
        #expect(failed.troubleText == "A check of #4 failed.")
        #expect(WorkStatus(.notLanded, .notPushed, branch: "cart").troubleText == "cart has work that is not pushed.")
        #expect(WorkStatus(.merged).troubleText == nil)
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
        checks.etaSeconds = nil
        checks.isOverdue = true
        #expect(checks.brief(polledAt: SampleBoard.now, now: SampleBoard.now) == "1 failed, 2 running, overdue")
        checks.overdueSeconds = 240
        #expect(checks.brief(polledAt: SampleBoard.now, now: SampleBoard.now) == "1 failed, 2 running, +4 min")
        #expect(
            checks.spokenBrief(polledAt: SampleBoard.now, now: SampleBoard.now)
                == "1 failed, 2 running, overdue by 4 min")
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
