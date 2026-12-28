import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct FeedDeskTests {
    /// Entries with numbers, of which `newest` is the last that happened.
    private final class Log {
        var newest = 250
        var answers = true
        var asked: [String] = []
        /// What was asked for waits for it.
        var gate: Signal?
        var isAtTop = false
    }

    private let board = SampleBoard()
    private let log = Log()

    init() {
        board.feeds = { [log] _, before, limit in
            log.asked.append("\(before) \(limit)")
            if let gate = log.gate { await gate.wait() }
            guard log.answers else { return nil }
            let first = Int(before).map { $0 - 1 } ?? log.newest
            let last = max(first - limit + 1, 1)
            let entries = stride(from: first, through: last, by: -1).map { n in
                changed(Activity()) { ($0.cursor, $0.sessionId) = ("\(n)", "claude:1") }
            }
            return ActivityPage(entries: entries, more: last > 1 ? "\(last)" : "")
        }
    }

    private func desk(rest: Duration = .milliseconds(1)) -> FeedDesk {
        FeedDesk(board, SampleBoard.home.fingerprint, FeedQuery(), rest: rest)
    }

    private func follow(_ desk: FeedDesk) -> Task<Void, Never> {
        Task { [log] in await desk.follow { log.isAtTop } }
    }

    private func has(_ desk: FeedDesk, _ numbers: ClosedRange<Int>) async throws {
        let wanted = numbers.reversed().map { "\($0)" }
        try await waitUntil("it has \(numbers)") {
            desk.loaded.feed?.entries.map(\.cursor) == wanted && !desk.loaded.isLoadingOlder
        }
    }

    private func end(_ task: Task<Void, Never>) async {
        task.cancel()
        await task.value
    }

    @Test func loadsPagesAndKeepsThemAsNewsCome() async throws {
        let desk = desk()
        let task = follow(desk)
        try await has(desk, 151...250)
        desk.loadOlder()
        #expect(desk.loaded.isLoadingOlder)
        desk.loadOlder()
        try await has(desk, 51...250)
        #expect(log.asked == [" 100", "151 100"], "one at a time")
        desk.loadOlder()
        try await has(desk, 1...250)
        desk.loadOlder()
        #expect(desk.loaded.feed?.more == "" && !desk.loaded.isLoadingOlder)
        log.newest = 252
        board.tellOfActivity()
        try await has(desk, 1...252)
        #expect(log.asked.last == " 250", "all that shows is asked for")
        await end(task)
    }

    @Test func nothingStaysWhenThisDeviceWasRemoved() async throws {
        let desk = desk()
        let task = follow(desk)
        try await has(desk, 151...250)
        board.state = BoardState(collector: SampleBoard.home, link: .removed, isLoaded: true)
        try await waitUntil("it is empty") { desk.loaded == LoadedFeed() }
        await end(task)
    }

    /// Whoever is there needs nothing older, and it is asked for again when it is wanted.
    @Test func atTheTopOnlyThePageOfTheNewestIsAskedFor() async throws {
        let desk = desk()
        let task = follow(desk)
        try await has(desk, 151...250)
        desk.loadOlder()
        try await has(desk, 51...250)
        log.isAtTop = true
        log.newest = 251
        board.tellOfActivity()
        try await has(desk, 152...251)
        #expect(log.asked.last == " 100")
        await end(task)
    }

    @Test func asksForNothingWhileNobodyFollows() async throws {
        let desk = desk()
        await end(follow(desk))
        let task = follow(desk)
        try await has(desk, 151...250)
        await end(task)
        let count = log.asked.count
        log.newest = 260
        board.tellOfActivity()
        board.state.dataAt = SampleBoard.now.adding(seconds: 9)
        desk.tryAgain()
        #expect(await staysFalse { log.asked.count != count })
        // What it had is there at once, and then the news.
        #expect(desk.loaded.feed?.entries.first?.cursor == "250")
        let again = follow(desk)
        try await has(desk, 151...260)
        await end(again)
    }

    @Test func twoThatShowItAskOnce() async throws {
        let desk = desk()
        let first = follow(desk)
        let second = follow(desk)
        try await has(desk, 151...250)
        await end(first)
        log.newest = 251
        board.tellOfActivity()
        try await has(desk, 151...251)
        #expect(log.asked.count == 2)
        await end(second)
        #expect(!desk.isFollowed)
    }

    @Test func aPageThatWasLeftIsNotLoadingAnyMore() async throws {
        let desk = desk()
        let task = follow(desk)
        try await has(desk, 151...250)
        let gate = Signal()
        log.gate = gate
        desk.loadOlder()
        try await waitUntil("it is asked for") { log.asked.count == 2 }
        await end(task)
        #expect(!desk.loaded.isLoadingOlder)
        gate.set()
        #expect(await staysFalse { desk.loaded.feed?.entries.count != 100 })
    }

    @Test func saysWhatFailedAndTriesAgain() async throws {
        log.answers = false
        let desk = desk()
        let task = follow(desk)
        try await waitUntil("it failed") { desk.loaded.failed == .newest }
        #expect(desk.loaded.feed == nil)
        log.answers = true
        desk.tryAgain()
        try await has(desk, 151...250)
        #expect(desk.loaded.failed == nil)
        log.answers = false
        desk.loadOlder()
        try await waitUntil("the older ones failed") { desk.loaded.failed == .older && !desk.loaded.isLoadingOlder }
        #expect(desk.loaded.feed?.entries.count == 100)
        let count = log.asked.count
        desk.loadOlder()
        #expect(log.asked.count == count, "only by hand")
        log.answers = true
        desk.tryAgain()
        try await has(desk, 51...250)
        #expect(desk.loaded.failed == nil)
        await end(task)
    }

    /// The banner says it, and the list comes by itself.
    @Test func withoutAConnectionNothingFailed() async throws {
        board.state = SampleBoard.with(.closed)
        let desk = desk()
        let task = follow(desk)
        desk.tryAgain()
        #expect(await staysFalse { desk.loaded != LoadedFeed() || !log.asked.isEmpty })
        board.state = SampleBoard.connected
        try await has(desk, 151...250)
        // It was loaded anew, as after a reset of the stream.
        log.newest = 251
        board.state.dataAt = SampleBoard.now.adding(seconds: 9)
        try await has(desk, 151...251)
        // A session that changes is no news for it.
        let count = log.asked.count
        board.state.data.sessions = []
        #expect(await staysFalse { log.asked.count != count })
        await end(task)
    }

    @Test func anotherCollectorIsNotAsked() async throws {
        let desk = desk()
        let task = follow(desk)
        try await has(desk, 151...250)
        board.state.collector = ShownCollector(fingerprint: fingerprint("f"), name: "Office")
        let count = log.asked.count
        board.tellOfActivity()
        #expect(await staysFalse { log.asked.count != count })
        await end(task)
    }

    @Test func restsBetweenTwoRequestsButLosesNoNews() async throws {
        let desk = desk(rest: .milliseconds(30))
        let gate = Signal()
        log.gate = gate
        let task = follow(desk)
        try await waitUntil("the first request runs") { log.asked.count == 1 }
        for _ in 0..<20 { board.tellOfActivity() }
        #expect(await staysFalse { log.asked.count > 1 }, "it still runs")
        log.newest = 251
        log.gate = nil
        gate.set()
        try await has(desk, 152...251)
        #expect(await staysFalse { log.asked.count > 2 }, "the twenty were one")
        await end(task)
    }

    @Test func theLastFewListsAreKept() async throws {
        let desks = FeedDesks(board, most: 2)
        let home = SampleBoard.home.fingerprint
        let first = desks.desk(of: home, FeedQuery())
        let notices = desks.desk(of: home, FeedQuery(onlyNotices: true))
        #expect(first !== notices && first === desks.desk(of: home, FeedQuery()))
        _ = desks.desk(of: fingerprint("f"), FeedQuery())
        #expect(first === desks.desk(of: home, FeedQuery()))
        #expect(notices !== desks.desk(of: home, FeedQuery(onlyNotices: true)), "the oldest one went")

        let task = follow(first)
        try await waitUntil("it is in use") { first.isFollowed }
        for digit in ["a", "b", "c"] { _ = desks.desk(of: fingerprint(digit), FeedQuery()) }
        #expect(first === desks.desk(of: home, FeedQuery()), "one that shows stays")
        await end(task)
    }
}
