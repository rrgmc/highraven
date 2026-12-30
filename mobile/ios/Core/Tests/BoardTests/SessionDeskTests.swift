import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct SessionDeskTests {
    private let board = SampleBoard()
    private let now = time("2026-12-01T12:30:00Z")
    private let desk: SessionDesk
    private let target = SessionTarget("claude:2")

    init() {
        desk = SessionDesk(board, rest: .milliseconds(5)) { [now] in now }
    }

    private func waitFor(_ what: String, _ isIt: (OpenSession) -> Bool) async throws -> OpenSession {
        try await waitUntil(what) { desk.open.map(isIt) == true }
        return try #require(desk.open)
    }

    private func sampled() throws -> Session { try #require(SampleBoard.connected.data.session(target.sessionId)) }

    private func changeSession(_ how: (inout Session) -> Void) {
        board.state.data.sessions = board.state.data.sessions.map {
            $0.id == target.sessionId ? changed($0, how) : $0
        }
    }

    private func page(_ numbers: some Sequence<Int>, more: String = "") -> SessionHistory {
        SessionHistory(
            page: ActivityPage(entries: numbers.map { n in changed(Activity()) { $0.cursor = "\(n)" } }, more: more))
    }

    @Test func showsTheCopyAtOnceAndThenWhatTheCollectorSays() async throws {
        let fresh = changed(try sampled()) { $0.cwd = "/new" }
        board.sessions = { _ in .here(fresh) }
        desk.open(target)
        #expect(desk.open?.session?.title == "Speed up the tests")
        #expect(desk.open?.receivedAt == nil)
        let open = try await waitFor("all is there") { $0.receivedAt != nil && $0.timeline != nil }
        #expect(open.session?.cwd == "/new")
        #expect(open.receivedAt == now)
        desk.close()
        #expect(desk.open == nil)
    }

    @Test func followsTheSession() async throws {
        desk.open(target)
        _ = try await waitFor("it is there") { $0.receivedAt != nil }
        changeSession { $0.state = .ended }
        _ = try await waitFor("it has ended") { $0.session?.state == .ended && $0.found == .here }
    }

    /// An answer that was on its way while the stream told of a change is older than that.
    @Test func aLateAnswerDoesNotCount() async throws {
        let old = try sampled()
        var answers = 0
        board.sessions = { [board] _ in
            answers += 1
            if answers == 1 {
                board.state.data.sessions = board.state.data.sessions.map {
                    $0.id == old.id ? changed($0) { $0.title = "New" } : $0
                }
            }
            return .here(old)
        }
        desk.open(target)
        let open = try await waitFor("the timeline is there") { $0.receivedAt != nil && $0.timeline != nil }
        #expect(open.session?.title == "New")
    }

    @Test func anArchivedOneIsAskedFor() async throws {
        let archived = changed(try sampled()) { $0.isArchived = true }
        board.sessions = { _ in .here(archived) }
        desk.open(target)
        _ = try await waitFor("it is there") { $0.receivedAt != nil }
        board.state.data.sessions = []
        _ = try await waitFor("it is archived") { $0.session?.isArchived == true && $0.found == .here }
    }

    @Test func oneThatIsGoneStaysAsItWas() async throws {
        desk.open(target)
        _ = try await waitFor("it is there") { $0.receivedAt != nil }
        board.state.data.sessions = []
        let open = try await waitFor("it is gone") { $0.found == .unknown }
        #expect(open.session?.title == "Speed up the tests")
    }

    @Test func oneThatWasNeverThereIsUnknown() async throws {
        desk.open(SessionTarget("claude:none"))
        let open = try await waitFor("it is unknown") { $0.found == .unknown }
        #expect(open.session == nil)
    }

    @Test func withoutAConnectionTheCopyShows() async throws {
        board.state = SampleBoard.with(.closed)
        desk.open(target)
        #expect(desk.open?.found == .here)
        #expect(await staysFalse { desk.open?.receivedAt != nil || desk.open?.timeline != nil })
        // And it loads the rest once the collector is back.
        board.state = SampleBoard.connected
        _ = try await waitFor("the rest is there") { $0.receivedAt != nil && $0.timeline != nil }
    }

    @Test func oneOfAnotherCollectorWaitsForIt() async throws {
        let other = fingerprint("f")
        desk.open(SessionTarget(target.sessionId, of: other))
        #expect(desk.open?.found == .otherCollector)
        #expect(desk.open?.session == nil)
        board.state.collector = ShownCollector(fingerprint: other, name: "Office")
        _ = try await waitFor("it is there") { $0.found == .here && $0.session != nil }
        // And back, with nothing left of it.
        board.state.collector = SampleBoard.home
        let open = try await waitFor("the other one shows") { $0.found == .otherCollector }
        #expect(open.session == nil && open.timeline == nil)
    }

    @Test func nothingOfItStaysWhenThisDeviceWasRemoved() async throws {
        desk.open(target)
        _ = try await waitFor("all of it is there") { $0.session != nil && $0.timeline != nil }
        board.state = BoardState(collector: SampleBoard.home, link: .removed, isLoaded: true)
        let open = try await waitFor("it is gone") { $0.found == .unknown }
        #expect(open.session == nil && open.timeline == nil)
    }

    @Test func loadsOlderPagesAndKeepsThem() async throws {
        let (newest, older) = (page([9, 8, 7], more: "7"), page([6, 5]))
        board.histories = { _, before in before.isEmpty ? newest : older }
        desk.open(target)
        _ = try await waitFor("the first page is there") { $0.timeline?.entries.count == 3 }
        desk.loadOlder()
        #expect(desk.open?.isLoadingOlder == true)
        _ = try await waitFor("the second page is there") { $0.timeline?.entries.count == 5 && !$0.isLoadingOlder }

        let next = page([10, 9, 8], more: "8")
        board.histories = { _, _ in next }
        board.tellOfActivity()
        let open = try await waitFor("the newest is there") { $0.timeline?.entries.first?.cursor == "10" }
        #expect(open.timeline?.entries.map(\.cursor) == (5...10).reversed().map { "\($0)" })
    }

    @Test func loadsOnWhileThePagesTellNothing() async throws {
        let told = SessionHistory(
            page: ActivityPage(
                entries: [
                    changed(Activity()) { ($0.cursor, $0.kind, $0.summary, $0.time) = ("7", .summary, "Done", .now) }
                ], more: "7"))
        let pages = ["": page([9], more: "9"), "9": page([8], more: "8"), "8": told, "7": page([6])]
        board.histories = { _, before in pages[before] }
        desk.open(target)
        _ = try await waitFor("the first page is there") { $0.timeline?.entries.count == 1 }
        desk.loadOlder()
        let open = try await waitFor("something is told") { !$0.isLoadingOlder }
        #expect(open.timeline?.entries.map(\.cursor) == ["9", "8", "7"], "and no more than needed")
        #expect(open.timeline?.more == "7")
    }

    @Test func saysThatTheTimelineFailedAndTriesAgain() async throws {
        board.histories = { _, _ in nil }
        desk.open(target)
        _ = try await waitFor("it failed") { $0.timelineFailed }
        let there = page([2, 1])
        board.histories = { _, _ in there }
        desk.tryAgain()
        let open = try await waitFor("it is there") { !$0.timelineFailed && $0.timeline != nil }
        #expect(open.timeline?.entries.count == 2)
    }

    @Test func anotherSessionTakesItsPlace() async throws {
        desk.open(target)
        _ = try await waitFor("it is there") { $0.timeline != nil }
        desk.open(SessionTarget("codex:3"))
        #expect(desk.open?.session?.title == "Write the install steps")
        #expect(desk.open?.timeline == nil)
        changeSession { $0.title = "Another" }
        _ = try await waitFor("its timeline is there") { $0.timeline != nil }
        #expect(desk.open?.session?.title == "Write the install steps")
    }
}
