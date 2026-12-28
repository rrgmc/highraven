import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct HoursDeskTests {
    private final class Log {
        var asked: [HoursRequest] = []
        var answer = HoursAnswer.noAnswer
        var gate: Signal?
        var now = SampleBoard.now
    }

    private let board = SampleBoard()
    private let log = Log()
    private let home = SampleBoard.home.fingerprint
    private let yesterday = HoursRequest(day: day("2026-11-30"))

    init() {
        log.answer = Self.answer("2026-12-01")
        board.days = { [log] in
            log.asked.append($0)
            if let gate = log.gate { await gate.wait() }
            return log.answer
        }
    }

    private static func answer(_ today: String, first: String = "2026-11-20") -> HoursAnswer {
        .here(HoursDay(json: json(#"{"day": "\#(today)", "today": "\#(today)", "first_day": "\#(first)"}"#)))
    }

    private func desks(tick: Duration = .seconds(3600), rest: Duration = .milliseconds(1), most: Int = 16) -> HoursDesks
    {
        HoursDesks(board, timing: HoursDesk.Timing(tick: tick, rest: rest), most: most) { [log] in log.now }
    }

    private func follow(_ desk: HoursDesk) -> Task<Void, Never> { Task { await desk.follow() } }

    private func end(_ task: Task<Void, Never>) async {
        task.cancel()
        await task.value
    }

    private func isAsked(_ count: Int) async throws {
        try await waitUntil("it is asked \(count) times") { log.asked.count >= count }
    }

    @Test func todayIsAskedForAgainAndAgain() async throws {
        let task = follow(desks(tick: .milliseconds(5)).desk(of: home, HoursRequest()))
        try await isAsked(4)
        await end(task)
        let count = log.asked.count
        board.tellOfActivity()
        #expect(await staysFalse { log.asked.count != count }, "nobody looks")
    }

    @Test func nothingStaysWhenThisDeviceWasRemoved() async throws {
        let desk = desks().desk(of: home, HoursRequest())
        let task = follow(desk)
        try await waitUntil("the day is there") { desk.loaded.day != nil }
        board.state = BoardState(collector: SampleBoard.home, link: .removed, isLoaded: true)
        try await waitUntil("it is empty") { desk.loaded == LoadedHours() }
        await end(task)
    }

    @Test func anotherDayIsAskedForWhenSomethingHappens() async throws {
        let task = follow(desks(tick: .milliseconds(5)).desk(of: home, yesterday))
        try await isAsked(1)
        #expect(await staysFalse { log.asked.count > 1 })
        board.tellOfActivity()
        try await isAsked(2)
        // With every load of the sessions, as what was missed before is not known.
        board.state.dataAt = SampleBoard.now.adding(seconds: 9)
        try await isAsked(3)
        #expect(log.asked.allSatisfy { $0 == yesterday })
        await end(task)
    }

    @Test func isNotAskedTwiceAtOnce() async throws {
        let gate = Signal()
        log.gate = gate
        let desk = desks().desk(of: home, yesterday)
        // Such as a view and its form.
        let (first, second) = (follow(desk), follow(desk))
        try await isAsked(1)
        for _ in 0..<5 { board.tellOfActivity() }
        #expect(await staysFalse { log.asked.count > 1 }, "the one before still runs")
        log.gate = nil
        gate.set()
        try await isAsked(2)
        #expect(await staysFalse { log.asked.count > 2 }, "all five at once")
        await end(first)
        board.tellOfActivity()
        try await isAsked(3)
        await end(second)
    }

    /// At midnight today is another day, with no word of anybody.
    @Test func todayGoesOnToTheNextDay() async throws {
        let desks = desks(tick: .milliseconds(5))
        let desk = desks.desk(of: home, HoursRequest())
        #expect(desks.days(of: home) == nil)
        let task = follow(desk)
        try await waitUntil("it is there") { desk.loaded.day?.day == day("2026-12-01") }
        #expect(desks.days(of: home) == KnownDays(today: day("2026-12-01"), first: day("2026-11-20")))
        log.answer = Self.answer("2026-12-02")
        try await waitUntil("it is the next day") { desk.loaded.day?.day == day("2026-12-02") }
        #expect(desks.days(of: home)?.today == day("2026-12-02"))
        await end(task)
    }

    @Test func aFailureKeepsWhatWasThereAndTheNextAnswerEndsIt() async throws {
        let desk = desks().desk(of: home, HoursRequest())
        let task = follow(desk)
        try await waitUntil("it is there") { desk.loaded.day != nil }
        log.answer = .noAnswer
        log.now = SampleBoard.now.adding(seconds: 60)
        board.tellOfActivity()
        try await waitUntil("it failed") { desk.loaded.failure == .noAnswer }
        #expect(desk.loaded.day?.day == day("2026-12-01"))
        #expect(desk.loaded.at == SampleBoard.now, "when the ones that show were asked for")
        log.answer = .refused
        desk.tryAgain()
        #expect(desk.loaded.failure == nil)
        try await waitUntil("it is refused") { desk.loaded.failure == .refused }
        log.answer = Self.answer("2026-12-01")
        desk.tryAgain()
        try await waitUntil("it is there again") { desk.loaded.at == log.now }
        #expect(desk.loaded.failure == nil)
        await end(task)
    }

    @Test func withoutAConnectionNothingIsAskedAndNothingFailed() async throws {
        board.state = SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer))
        let desk = desks(tick: .milliseconds(5)).desk(of: home, HoursRequest())
        let task = follow(desk)
        #expect(await staysFalse { !log.asked.isEmpty || desk.loaded != LoadedHours() })
        board.state = SampleBoard.connected
        try await waitUntil("it is there") { desk.loaded.day != nil }
        await end(task)
    }

    /// The request names no collector, so its answer is of the one that shows by then.
    @Test func theAnswerOfAnotherCollectorDoesNotCount() async throws {
        let gate = Signal()
        log.gate = gate
        let desks = desks()
        let desk = desks.desk(of: home, HoursRequest())
        let task = follow(desk)
        try await isAsked(1)
        board.state.collector = ShownCollector(fingerprint: fingerprint("f"), name: "Office")
        gate.set()
        #expect(await staysFalse { desk.loaded != LoadedHours() || desks.days(of: home) != nil })
        await end(task)
    }

    @Test func eachKeepsItsOwnAndOnlyTheLastOnes() async throws {
        let desks = desks(most: 3)
        let today = desks.desk(of: home, HoursRequest())
        let task = follow(today)
        try await waitUntil("it is there") { today.loaded.day != nil }
        let other = desks.desk(of: fingerprint("f"), HoursRequest())
        #expect(other.loaded.day == nil && desks.days(of: fingerprint("f")) == nil)
        for number in 1...5 { _ = desks.desk(of: home, HoursRequest(day: day("2026-11-0\(number)"))) }
        #expect(today === desks.desk(of: home, HoursRequest()), "one that shows stays")
        #expect(other !== desks.desk(of: fingerprint("f"), HoursRequest()))
        await end(task)
    }

    @Test func theDaysThatThereAre() {
        let days = KnownDays(today: day("2026-12-02"), first: day("2026-11-29"))
        #expect(days.all.map(\.description) == ["2026-12-02", "2026-12-01", "2026-11-30", "2026-11-29"])
        #expect(KnownDays(today: day("2026-12-02"), first: day("2026-12-02")).all.count == 1)
        #expect(KnownDays(today: day("2026-12-02"), first: day("0001-01-01")).all.count == 367)
    }
}
