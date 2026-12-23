import Foundation
import Meaning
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

    @Test func aStateLastsUntilTheNextOne() {
        let entries = [entry(9), entry(8, .notice), entry(5), entry(3, .start)]
        let lasted = Timeline(entries: entries).rows(in: .gmt).compactMap { row -> Int?? in
            if case .entry(_, let lasted) = row { .some(lasted) } else { nil }
        }
        // The first goes on, and neither a notice nor a start has a length.
        #expect(lasted == [nil, nil, 240, nil])
    }

    @Test func aDayIsThatOfTheTimeZone() {
        func days(_ zone: TimeZone) -> [LocalDate] {
            Timeline(entries: [entry(60), entry(0)]).rows(in: zone).compactMap { row in
                if case .day(let day, _) = row { day } else { nil }
            }
        }
        #expect(days(.gmt) == [day("2026-12-01")])
        // Noon and one o'clock are on both sides of midnight there.
        #expect(days(zone("+11:30")) == [day("2026-12-02"), day("2026-12-01")])
    }
}
