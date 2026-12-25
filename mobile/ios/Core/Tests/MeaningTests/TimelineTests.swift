import Foundation
@testable import Meaning
import TestSupport
import Testing

@Suite struct TimelineTests {
    private let start = time("2026-12-01T12:00:00Z")

    /// The higher its number, the newer it is: a minute each.
    private func entry(_ number: Int, _ kind: ActivityKind = .state) -> Activity {
        changed(Activity()) {
            $0.cursor = "\(number)"
            $0.time = start.adding(seconds: 60 * number)
            $0.kind = kind
            $0.state = .working
        }
    }

    private func page(_ numbers: some Sequence<Int>, more: String = "", isStartCut: Bool = false) -> SessionHistory {
        SessionHistory(page: ActivityPage(entries: numbers.map { entry($0) }, more: more), isStartCut: isStartCut)
    }

    private func cursors(_ timeline: Timeline) -> [Int] { timeline.entries.compactMap { Int($0.cursor) } }

    @Test func olderPagesFollowTheNewestOne() {
        let both = Timeline().withNewest(page((7...9).reversed(), more: "7")).withOlder(page((4...6).reversed()))
        #expect(cursors(both) == (4...9).reversed())
        #expect(both.more == "")
    }

    @Test func whatWasLoadedStaysWhenTheNewestPageIsAskedForAgain() {
        let loaded = Timeline().withNewest(page((7...9).reversed(), more: "7"))
            .withOlder(page((4...6).reversed(), more: "4"))
        let again = loaded.withNewest(page((8...11).reversed(), more: "8"))
        #expect(cursors(again) == (4...11).reversed())
        #expect(again.more == "4")
    }

    /// A late event writes the entries of its session anew.
    @Test func whatTheNewestPageNoLongerHasIsGone() {
        let loaded = Timeline().withNewest(page((7...9).reversed(), more: "7")).withOlder(page((4...6).reversed()))
        #expect(cursors(loaded.withNewest(page([10, 9, 7, 6], more: "6"))) == [10, 9, 7, 6, 5, 4])
        #expect(cursors(Timeline().withNewest(page([9, 8, 7])).withNewest(page([9, 7]))) == [9, 7])
    }

    /// With a hole between them, what is below it would have no way to be filled.
    @Test func olderPagesGoWhenTheyNoLongerMeetTheNewestOne() {
        let loaded = Timeline().withNewest(page((7...9).reversed(), more: "7"))
        let again = loaded.withNewest(page((20...30).reversed(), more: "20"))
        #expect(cursors(again) == (20...30).reversed())
        #expect(again.more == "20")
    }

    @Test func anEntryIsThereOnce() {
        let loaded = Timeline().withNewest(page((7...9).reversed(), more: "7")).withOlder(page((5...8).reversed()))
        #expect(cursors(loaded) == (5...9).reversed())
    }

    @Test func saysThatTheLogBeganLaterOnlyAtItsEnd() {
        let first = Timeline().withNewest(page((7...9).reversed(), more: "7", isStartCut: true))
        #expect(!first.isCut)
        #expect(first.withOlder(page((4...6).reversed(), isStartCut: true)).isCut)
    }

    // The rules are in tests/cases/timeline.json. Only what a phone has besides is tested here.

    @Test func noTwoRowsHaveTheSameID() {
        // The clock was set back in between.
        let prompts = [60, -1441, 10].map { number in changed(entry(number)) { $0.isMyPrompt = true } }
        let rows = Timeline(entries: prompts + [entry(0, .start)]).rows(in: .gmt)
        #expect(rows.count { if case .day = $0 { true } else { false } } == 3)
        #expect(Set(rows.map(\.id)).count == rows.count)
    }

    @Test func aSpellThatGoesOnEndsWithTheDay() throws {
        guard case .day(let day) = Timeline(entries: [entry(0)]).rows(in: .gmt).first else {
            Issue.record("there is no day")
            return
        }
        #expect(day.goesOn)
        func end(_ now: Instant) -> Instant? { day.spells(until: now, in: .gmt).last?.to }
        #expect(end(start.adding(seconds: 60)) == start.adding(seconds: 60))
        #expect(end(start.adding(seconds: 86_400)) == time("2026-12-02T00:00:00Z"))
        // The clock of the session's computer is ahead.
        #expect(end(start.adding(seconds: -60)) == start)
    }

    /// Foundation's calendar is asked here only to compare.
    @Test(arguments: ["America/Sao_Paulo", "Europe/Lisbon", "Asia/Kathmandu", "Pacific/Kiritimati", "Africa/Cairo"])
    func aDayBeginsWhereTheCalendarHasIt(_ name: String) {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = zone(name)
        // 2018 had days without a midnight in Brazil, and 2026 has one in Egypt.
        for first in [day("2018-01-01"), day("2026-01-01")] {
            for number in 0..<365 {
                let date = first.adding(days: number)
                let parts = DateComponents(year: date.year, month: date.month, day: date.day, hour: 12)
                let noon = calendar.date(from: parts) ?? .distantPast
                let began = date.start(in: calendar.timeZone)
                #expect(began == Instant(calendar.startOfDay(for: noon)), "\(date)")
            }
        }
    }

    private func spell(_ from: Int, _ to: Int, _ spent: Spent) -> Spell {
        Spell(from: start.adding(seconds: from), to: start.adding(seconds: to), spent: spent)
    }

    private func part(_ left: Double, _ right: Double, _ spent: Spent, rest: Int? = nil) -> StripPart {
        StripPart(left: left, right: right, spent: spent, rest: rest)
    }

    @Test func aStripGivesEachSpellItsShare() {
        // A gap of 1 after each, and 2 that each has at least.
        let parts = strip(of: [spell(0, 216, .working), spell(216, 282, .waiting)], width: 100) { _ in 0 }
        #expect(parts.map { part($0.left.rounded(), $0.right.rounded(), $0.spent) } == [
            part(0, 74, .working), part(75, 99, .waiting),
        ])
    }

    @Test func aLongRestIsOnlyItsDuration() {
        let spells = [spell(0, 60, .working), spell(60, 7_260, .idle), spell(7_260, 7_320, .working)]
        #expect(strip(of: spells, width: 100) { _ in 20 } == [
            part(0, 39, .working), part(40, 60, .idle, rest: 7_200), part(60, 99, .working),
        ])
        // No room for the text: only a gap.
        #expect(strip(of: spells, width: 100) { _ in 60 } == [part(0, 46, .working), part(53, 99, .working)])
    }

    @Test func aCrowdedStripShowsWhatTookTheMostTime() {
        let crowd = (0..<400).map { spell($0 * 10, $0 * 10 + 10, $0 % 4 == 3 ? .waiting : .working) }
        let parts = strip(of: crowd, width: 60) { _ in 0 }
        #expect(!parts.isEmpty && parts.allSatisfy { $0.spent == .working })
        #expect(parts.allSatisfy { 0 <= $0.left && $0.left < $0.right && $0.right <= 60 })
    }
}
