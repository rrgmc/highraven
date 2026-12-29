import Meaning
import Observation

/// An invented board, for previews and tests. Set `state` to show another.
@MainActor
@Observable
public final class SampleBoard: SessionBoard {
    public var state: BoardState

    @ObservationIgnored private let news = Broadcast<CollectorNews>(keeping: 64)
    @ObservationIgnored private let happened = Broadcast<Void>(keeping: 1)

    /// What `history` answers.
    @ObservationIgnored public var histories: (_ sessionId: String, _ before: String) async -> SessionHistory? = {
        _, _ in SessionHistory()
    }
    /// What `feed` answers.
    @ObservationIgnored public var feeds: (FeedQuery, _ before: String, _ limit: Int) async -> ActivityPage? = {
        _, _, _ in ActivityPage()
    }
    /// What `hours` answers.
    @ObservationIgnored public var days: (HoursRequest) async -> HoursAnswer = { _ in .here(SampleBoard.someHours) }
    /// What `session` answers. Nil for one that `state` has, or that is unknown.
    @ObservationIgnored public var sessions: (_ sessionId: String) async -> FoundSession? = { _ in nil }
    /// What `change` answers. It changes `state` itself where the collector would tell of it.
    @ObservationIgnored public var changes: (_ sessionId: String, SessionChange) async -> ChangeAnswer = {
        _, _ in .done
    }
    /// What `setLook` answers. It changes `state` itself where the collector would tell of it.
    @ObservationIgnored public var looks: (ChosenLook) async -> LookAnswer = { _ in .done }

    public init(_ state: BoardState = SampleBoard.connected) {
        self.state = state
    }

    /// As if the collector had sent it.
    public func tell(_ notice: CollectorNotice) { news.send(.notice(notice)) }

    public func tellHandled(_ notices: Set<Int>, of collector: Fingerprint) {
        news.send(.handled(notices, of: collector))
    }

    /// As if something had happened in a session.
    public func tellOfActivity() { happened.send(()) }

    public func notices() -> AsyncStream<CollectorNews> { news.listen() }
    public func activity() -> AsyncStream<Void> { happened.listen() }
    public func tryNow() {}

    public func history(of sessionId: String, before: String) async -> SessionHistory? {
        await histories(sessionId, before)
    }

    public func feed(
        of collector: Fingerprint, _ query: FeedQuery, before: String, limit: Int
    ) async -> ActivityPage? {
        isLive(collector) ? await feeds(query, before, limit) : nil
    }

    public func hours(_ request: HoursRequest) async -> HoursAnswer { await days(request) }

    public func session(_ sessionId: String) async -> FoundSession {
        await sessions(sessionId) ?? state.data.session(sessionId).map(FoundSession.here) ?? .unknown
    }

    public func keepArchived() async { await Signal().wait() }

    public func change(
        _ sessionId: String, of collector: Fingerprint, _ change: SessionChange
    ) async -> ChangeAnswer {
        isLive(collector) ? await changes(sessionId, change) : .noAnswer
    }

    public func setLook(_ chosen: ChosenLook, of collector: Fingerprint) async -> LookAnswer {
        isLive(collector) ? await looks(chosen) : .noAnswer
    }

    private func isLive(_ collector: Fingerprint) -> Bool {
        state.isLive && state.collector?.fingerprint == collector
    }
}

extension SampleBoard {
    /// When `connected` is: 2026-12-01, 12:00 UTC.
    public nonisolated static let now = Instant(milliseconds: 1_796_126_400_000)

    public nonisolated static let home = ShownCollector(
        fingerprint: Fingerprint(publicKey: .init("sample".utf8)), name: "Home")

    public nonisolated static let connected = BoardState(
        collector: home, link: .connected,
        data: BoardData(sessions: Session.list(from: read(someSessions)), usage: someUsage),
        dataAt: now, isLoaded: true)

    public nonisolated static let notPaired = BoardState(isLoaded: true)

    /// The same board, as it shows while something is in the way.
    public nonisolated static func with(_ link: LinkState) -> BoardState {
        var state = connected
        state.link = link
        state.dataAt = now.adding(seconds: -1200)
        return state
    }

    /// Two accounts, one of them near its limit, and one that has none.
    public nonisolated static let someUsage = UsageReading.list(
        from: read(
            """
            {"usage": [
              {"agent": "claude", "account_id": "a1", "account_place": "~/.claude", "machine": "laptop",
               "taken_at": "2026-12-01T11:56:00Z",
               "limits": [{"minutes": 300, "used": 12, "resets_at": "2026-12-01T14:00:00Z"},
                 {"minutes": 10080, "used": 40, "resets_at": "2026-12-05T15:00:00Z"},
                 {"minutes": 10080, "scope": "Fable", "used": 3}]},
              {"agent": "codex", "account_id": "b2", "account_place": "~/.codex", "machine": "desk",
               "taken_at": "2026-12-01T10:15:00Z",
               "limits": [{"minutes": 300, "used": 90, "resets_at": "2026-12-01T11:00:00Z"},
                 {"minutes": 10080, "used": 85, "resets_at": "2026-12-04T09:30:00Z"}]},
              {"agent": "claude", "account_id": "c3", "account_place": "~/.claude-api", "machine": "desk",
               "taken_at": "2026-12-01T12:00:00Z", "trouble": "no_plan"}
            ]}
            """))

    /// Of the day of `now`, until then.
    public nonisolated static let someHours = HoursDay(json: read(hoursOfADay))

    nonisolated static func read(_ text: String) -> JSONObject { jsonObject(of: text) ?? [:] }

    private nonisolated static let someSessions = """
        {"sessions": [
          {"id": "claude:1", "agent": "claude", "machine": "laptop", "project": "example/shop",
           "title": "Add a search field", "state": "needs_input", "state_since": "2026-12-01T11:52:00Z",
           "wait": "e1",
           "needs": {"reason": "question", "message": "Should the search also look in old orders?"},
           "last_event_at": "2026-12-01T11:52:00Z"},
          {"id": "claude:2", "agent": "claude", "machine": "desk", "project": "example/shop",
           "title": "Speed up the tests", "state": "working", "state_since": "2026-12-01T11:58:00Z",
           "last_event_at": "2026-12-01T11:59:30Z",
           "tasks": [{"text": "Measure", "status": "completed"},
                     {"text": "Share the database", "status": "in_progress"}]},
          {"id": "codex:3", "agent": "codex", "machine": "desk", "project": "example/docs",
           "title": "Write the install steps", "state": "finished", "state_since": "2026-12-01T10:15:00Z",
           "last_event_at": "2026-12-01T10:15:00Z"}
        ]}
        """

    private nonisolated static let hoursOfADay = """
        {"day": "2026-12-01", "today": "2026-12-01", "first_day": "2026-11-24", "hours": [
          {"start": "2026-12-01T12:00:00Z", "end": "2026-12-01T13:00:00Z", "current": true, "needs_input": 1,
           "counted_seconds": 0, "lines": [], "sessions": []},
          {"start": "2026-12-01T11:00:00Z", "end": "2026-12-01T12:00:00Z", "needs_input": 1, "ended": 2,
           "worked_seconds": 4500, "counted_seconds": 4500,
           "lines": [{"session": "claude:1", "title": "Add a search field", "project": "example/shop",
             "machine": "laptop", "summary": "The field finds old orders too",
             "summary_at": "2026-12-01T11:40:00Z", "state": "needs_input"}],
           "sessions": [
             {"session": "claude:2", "title": "Speed up the tests", "project": "example/shop", "machine": "desk",
              "worked_seconds": 3000, "background_seconds": 1200, "idle_seconds": 600, "counted_seconds": 3000},
             {"session": "claude:1", "title": "Add a search field", "project": "example/shop",
              "machine": "laptop", "worked_seconds": 1500, "waiting_seconds": 480, "counted_seconds": 1500}]},
          {"start": "2026-12-01T10:00:00Z", "end": "2026-12-01T11:00:00Z", "stuck": 1,
           "worked_seconds": 900, "counted_seconds": 900, "lines": [],
           "sessions": [{"session": "codex:3", "title": "Write the install steps", "project": "example/docs",
             "machine": "desk", "worked_seconds": 900, "counted_seconds": 900}]}
        ]}
        """
}
