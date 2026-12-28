import Foundation
import Meaning
import Observation

/// Follows the shown collector while somebody looks (docs/mobile.md, "Connection"). It keeps the last
/// copy at hand and on disk, and connects again by itself, at once when the network changes.
@MainActor
@Observable
public final class LiveBoard: SessionBoard {
    struct Timing: Sendable {
        /// Before the second try. It doubles with each.
        var firstWait: Duration = .seconds(1)
        var lastWait: Duration = .seconds(30)
        var answer: Duration = .seconds(20)
        /// For the word that nobody follows any more, as the system soon stops the app.
        var goodbye: Duration = .seconds(2)
        /// Before it says again that it follows, when that got no answer.
        var followAgain: Duration = .seconds(15)
        /// The collector sends a comment every 25 s, so more silence than this is a dead connection.
        var silence: Duration = .seconds(40)
    }

    public internal(set) var state = BoardState()

    @ObservationIgnored let collectors: CollectorList
    @ObservationIgnored let copies: LastCopies
    @ObservationIgnored let timing: Timing
    @ObservationIgnored let clock: () -> Instant
    @ObservationIgnored let news = Broadcast<CollectorNews>(keeping: 64)
    @ObservationIgnored let happened = Broadcast<Void>(keeping: 1)
    /// Ends the wait for the next try.
    @ObservationIgnored let hurry = Signal()

    /// Where the shown collector answers now, for a question besides the stream.
    @ObservationIgnored var connection: Connection?

    struct Connection {
        let collector: Fingerprint
        let client: PinnedClient
        let address: Address
        let token: Token
    }

    /// How many show the archived sessions now.
    @ObservationIgnored private(set) var archivedNeeds = 0
    @ObservationIgnored private var isLookedAt = false
    @ObservationIgnored private var pausedSince: Instant?
    @ObservationIgnored private var following: Following?
    @ObservationIgnored private var showing: Task<Void, Never>?
    /// What `showing` is for.
    @ObservationIgnored private var wanted: Wanted?
    /// Whose copies may stay.
    @ObservationIgnored private var kept: Set<Fingerprint> = []

    private struct Wanted: Equatable {
        var shown: PairedCollector?
        var isLoaded: Bool
        var isLookedAt: Bool
        var pausedSince: Instant?
    }

    public convenience init(collectors: CollectorList, copies: LastCopies) {
        self.init(collectors: collectors, copies: copies, timing: Timing())
    }

    init(
        collectors: CollectorList, copies: LastCopies, timing: Timing, clock: @escaping () -> Instant = { Instant.now }
    ) {
        self.collectors = collectors
        self.copies = copies
        self.timing = timing
        self.clock = clock
        collectors.onChange { [weak self] in self?.listChanged() }
        listChanged()
    }

    /// Whether the app shows, on which everything here depends.
    public func setLookedAt(_ looks: Bool) {
        isLookedAt = looks
        update()
    }

    /// Asks nobody from then on, whoever looks, until it is nil again.
    public func setPaused(since: Instant?) {
        pausedSince = since
        update()
    }

    /// How it stands while there is no connection by the user's wish.
    var restingLink: LinkState { pausedSince.map { .paused(since: $0) } ?? .closed }

    /// Waits for the end of what an earlier change began. After `setLookedAt(false)` the collector then
    /// knows that nobody looks, and the last copy is on disk.
    public func settle() async {
        await showing?.value
    }

    /// This device uses another network now, or has one again: the old connection is given up.
    public func networkChanged() {
        following?.networkChanged()
        hurry.set()
    }

    public func tryNow() { hurry.set() }

    private func listChanged() {
        let list = collectors.state
        let isOneOfSeveral = list.all.count > 1
        if state.collector != nil && state.collector?.isOneOfSeveral != isOneOfSeveral {
            state.collector?.isOneOfSeveral = isOneOfSeveral
        }
        let now = Set(list.all.map(\.fingerprint).filter(list.mayKeep))
        // Also after the start, for what an earlier run could not delete.
        if list.isLoaded && (wanted?.isLoaded != true || !kept.isSubset(of: now)) {
            Task { [copies] in await copies.sweep() }
        }
        kept = now
        update()
    }

    private func update() {
        let list = collectors.state
        let next = Wanted(shown: list.shown, isLoaded: list.isLoaded, isLookedAt: isLookedAt, pausedSince: pausedSince)
        if next == wanted { return }
        wanted = next
        let before = showing
        before?.cancel()
        showing = Task { [weak self] in
            await before?.value
            if !Task.isCancelled { await self?.show(next) }
        }
    }

    private func show(_ wanted: Wanted) async {
        guard let shown = wanted.shown else {
            state = BoardState(isLoaded: wanted.isLoaded)
            return
        }
        let about = ShownCollector(
            fingerprint: shown.fingerprint, name: shown.name, isOneOfSeveral: collectors.state.all.count > 1)
        if shown.ended == .removed {
            state = BoardState(collector: about, link: .removed, isLoaded: true)
            return
        }
        if state.collector?.fingerprint == shown.fingerprint {
            state.collector = about
        } else {
            let copy = await copies.read(shown.fingerprint)
            state = BoardState(collector: about, data: copy?.data ?? BoardData(), dataAt: copy?.at, isLoaded: true)
        }
        switch (shown.ended, shown.token) {
        case (.moved(let primary), _): state.link = .moved(to: primary)
        case (.removed, _): state.link = .removed
        case (nil, nil): state.link = .tokenLost
        case (nil, let token?):
            guard wanted.isLookedAt, wanted.pausedSince == nil, !Task.isCancelled else {
                state.link = restingLink
                return
            }
            let following = Following(self, shown, token)
            self.following = following
            await following.run()
            self.following = nil
        }
    }

    // What the screens ask.

    public func notices() -> AsyncStream<CollectorNews> { news.listen() }

    public func activity() -> AsyncStream<Void> { happened.listen() }

    public func history(of sessionId: String, before: String) async -> SessionHistory? {
        var query = ["details": "1"]
        if !before.isEmpty { query["before"] = before }
        return await ask("GET", ["sessions", sessionId, "history"], query: query).json.map(SessionHistory.init(json:))
    }

    public func feed(
        of collector: Fingerprint, _ query: FeedQuery, before: String, limit: Int
    ) async -> ActivityPage? {
        var page = query.parameters
        page["limit"] = String(limit)
        if !before.isEmpty { page["before"] = before }
        guard let json = await ask("GET", ["activity"], query: page, of: collector).json else { return nil }
        // Up to a thousand entries, and a screen waits for them.
        return await inBackground { ActivityPage(json: json) }
    }

    public func hours(_ request: HoursRequest) async -> HoursAnswer {
        switch await ask("GET", ["hours"], query: request.query) {
        case .ok(let json): .here(HoursDay(json: json))
        case .refused, .nonsense: .refused
        case .unreachable, .wrongKey, .notAllowed: .noAnswer
        }
    }

    public func session(_ sessionId: String) async -> FoundSession {
        switch await ask("GET", ["sessions", sessionId]) {
        case .ok(let json): .here(Session(json: json))
        case .refused(status: 404, _): .unknown
        default: .noAnswer
        }
    }

    public func keepArchived() async {
        archivedNeeds += 1
        following?.archivedNeedsChanged()
        await Signal().wait()
        archivedNeeds -= 1
    }

    public func change(
        _ sessionId: String, of collector: Fingerprint, _ change: SessionChange
    ) async -> ChangeAnswer {
        switch await ask("PUT", ["sessions", sessionId, change.path], body: change.body, of: collector) {
        case .ok: .done
        case .refused(status: 404, _): .unknown
        case .refused(status: 409, _): .outdated
        case .refused: .refused
        default: .noAnswer
        }
    }

    public func setLook(_ chosen: ChosenLook, of collector: Fingerprint) async -> LookAnswer {
        switch await ask("PUT", ["looks"], body: chosen.json, of: collector) {
        case .ok: .done
        case .refused(_, let refusal) where refusal.code == "read_only": .readOnly
        case .refused: .refused
        default: .noAnswer
        }
    }

    /// Unreachable while there is no connection, and when another collector shows than the one meant.
    private func ask(
        _ method: String, _ path: [String], query: [String: String] = [:], body: JSONObject? = nil,
        of collector: Fingerprint? = nil
    ) async -> Answer {
        guard let now = connection, collector == nil || now.collector == collector else { return .unreachable }
        return await now.client.send(
            method, now.address, path, query: query, body: body, token: now.token, limit: timing.answer)
    }
}

/// Away from the main thread, for what takes long enough to be seen.
@concurrent
func inBackground<Value: Sendable>(_ work: @Sendable () -> Value) async -> Value { work() }
