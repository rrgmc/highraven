import Foundation
import Meaning

/// The shown collector, for as long as it is shown and somebody looks: one connection after another.
@MainActor
final class Following {
    private unowned let board: LiveBoard
    private let collector: PairedCollector
    private let token: Token
    private let timing: LiveBoard.Timing
    private var client: PinnedClient

    /// What one connection waits for. It comes one by one, so nothing here needs a lock.
    private enum Happening: Sendable {
        /// The search for an address where it answers has ended.
        case reached(Reached)
        case stream(StreamPart)
        /// The load with this number has ended, with the board or with the answer that kept it from it.
        case loaded(Int, Result<Loaded, NotLoaded>)
        case accounts([Account])
        case networkChanged
    }

    /// How one connection ended.
    private enum End {
        case lost(Answer?)
        case networkChanged
    }

    private struct NotLoaded: Error {
        var why: Answer
    }

    private struct Loaded: Sendable {
        var sessions: [Session]
        var categories: Categories
        // Nil for what did not come. Without these the board is still worth showing.
        var accounts: [Account]?
        var forgeTroubles: [ForgeTrouble]?
        var looks: Answer
        var attention: Answer
        /// An older collector refuses them. Then only those of the stream have a mark.
        var notices: NoticeList?
    }

    /// Of the connection that there is.
    private var tell: AsyncStream<Happening>.Continuation?
    /// What this connection has begun. It ends with it.
    private var tasks: [Task<Void, Never>] = []
    /// Says that this device follows, until the collector has answered. It ends with the connection too.
    private var telling: Task<Void, Never>?

    private var sessions: [String: Session] = [:]
    /// The IDs of `sessions`, in the order in which they came.
    private var order: [String] = []
    /// Whether `sessions` were loaded with the archived ones. Those stay until they are loaded again.
    private var hasArchived = false

    /// Where it answered last.
    private var place: Address?
    private var lastNotice = ""
    private var lastHeard: Instant

    // While the list is loaded: what the stream says meanwhile counts after it. When the list was the
    // newer one, the stream says so again.
    private var loading: Task<Void, Never>?
    private var loads = 0
    private var meanwhile: [StreamEvent] = []
    private var isAskingForAccounts = false

    init(_ board: LiveBoard, _ collector: PairedCollector, _ token: Token) {
        self.board = board
        self.collector = collector
        self.token = token
        timing = board.timing
        client = PinnedClient(key: collector.fingerprint)
        lastHeard = board.clock()
    }

    func networkChanged() { tell?.yield(.networkChanged) }

    func archivedNeedsChanged() {
        let hasBegun = board.state.isLive || loading != nil
        if board.archivedNeeds > 0 && !hasArchived && hasBegun { startLoading() }
    }

    /// Until its task is cancelled, or until this device has to be paired again.
    func run() async {
        var since = board.clock()
        var trouble: Trouble?
        var wait = timing.firstWait
        while !Task.isCancelled {
            say(.trying(since: since, trouble))
            board.hurry.clear()
            let end = await connect()
            if board.state.isLive {
                since = lastHeard
                wait = timing.firstWait
            }
            if Task.isCancelled { break }
            guard case .lost(let why) = end else {
                // Nothing is known against the new network, and the idle connections are of the old one.
                trouble = nil
                await pause(.trying(since: since, nil))
                client.close()
                client = PinnedClient(key: collector.fingerprint)
                continue
            }
            trouble = Trouble(why)
            await pause(.trying(since: since, trouble))
            if case .refused(let status, let refusal) = why {
                if status == 401 {
                    // The list changes with it, on which the board begins anew.
                    board.collectors.end(
                        collector.fingerprint, refusal.code == "moved" ? .moved(to: refusal.primary) : .removed)
                    return
                }
                // It will hardly take next second what it refuses now.
                if status < 500 { wait = timing.lastWait }
            }
            await board.hurry.wait(atMost: wait)
            wait = min(wait * 2, timing.lastWait)
        }
        // In a task of its own, as this one is cancelled.
        await Task { await leave() }.value
    }

    private func leave() async {
        let wasLive = board.state.isLive
        async let told = wasLive ? follow(false, limit: timing.goodbye) : nil
        await pause(board.restingLink)
        _ = await told
        client.close()
    }

    private func connect() async -> End {
        let (happenings, tell) = AsyncStream.makeStream(of: Happening.self)
        self.tell = tell
        defer {
            self.tell = nil
            tell.finish()
            loading?.cancel()
            loading = nil
            telling?.cancel()
            telling = nil
            for task in tasks { task.cancel() }
            tasks = []
            meanwhile = []
            isAskingForAccounts = false
        }
        // Where it was a moment ago is the likeliest.
        let places = ((place.map { [$0] } ?? []) + collector.addresses.literalsFirst).withoutRepeats
        if let only = places.first, places.count == 1 {
            openStream(at: only)
        } else {
            begin { [client] in tell.yield(.reached(await client.reach(places))) }
        }
        for await happening in happenings {
            switch happening {
            case .networkChanged: return .networkChanged
            case .reached(.nowhere(let why)): return .lost(why)
            case .reached(.at(let address, health: _)): openStream(at: address)
            case .stream(.heard): lastHeard = board.clock()
            case .stream(.ended(let why)): return .lost(why)
            case .stream(.event(let event)): if let end = take(event) { return end }
            case .loaded(let number, let result):
                guard number == loads else { continue }  // one that a later load took the place of
                switch result {
                case .success(let loaded): await show(loaded)
                case .failure(let failed): return .lost(failed.why)
                }
            case .accounts(let accounts):
                isAskingForAccounts = false
                board.state.data.accounts = accounts
            }
        }
        return .lost(nil)
    }

    private func begin(_ work: @escaping @Sendable () async -> Void) {
        tasks.append(Task.detached(operation: work))
    }

    private func openStream(at address: Address) {
        place = address
        let parts = client.follow(address, ["stream"], token: token, lastId: lastNotice, silence: timing.silence)
        begin { [tell] in
            for await part in parts { tell?.yield(.stream(part)) }
        }
    }

    /// Not nil when this event says that the connection is over.
    private func take(_ event: ServerEvent) -> End? {
        if !event.id.isEmpty { lastNotice = event.id }
        guard let change = StreamEvent(event: event.name, data: event.data) else { return nil }
        switch change {
        case .reset:
            startLoading()
            // With each stream, as it counts for as long as that is open.
            telling?.cancel()
            telling = Task { await sayItFollows() }
        case .removed: return .lost(noMore("removed"))
        case .moved(let primary): return .lost(noMore("moved", primary))
        case .noticed(let notice):
            board.news.send(.notice(CollectorNotice(collector: collector.fingerprint, notice: notice)))
            mark { $0.add(notice, now: board.clock()) }
        case .noticesHandled(let notices):
            board.news.send(.handled(notices, of: collector.fingerprint))
            mark { $0.remove(notices) }
        case .activityChanged: board.happened.send(())
        // Nothing here uses the tokens for GitHub and GitLab yet. What will use them keeps them in
        // memory alone, and asks for them again here (docs/mobile.md, "What a viewer may do").
        case .forgeAccessChanged: break
        case .sessionChanged, .categoriesChanged, .looksChanged, .forgeTroublesChanged:
            if loading == nil { apply(change) } else { meanwhile.append(change) }
        }
        return nil
    }

    private func apply(_ change: StreamEvent) {
        switch change {
        case .sessionChanged(let session):
            keep(session)
            putSessions(into: &board.state.data)
            mark { $0.look(at: session.id, session.isArchived ? nil : session) }
            askForAccount(of: session)
        case .categoriesChanged(let categories): board.state.data.categories = categories
        case .looksChanged(let looks): board.state.data.looks = looks
        case .forgeTroublesChanged(let troubles): board.state.data.forgeTroubles = troubles
        default: break
        }
    }

    /// Nothing is drawn again when it changes none.
    private func mark(_ change: (inout NoticeMarks) -> Void) {
        var marks = board.state.notices
        change(&marks)
        if marks != board.state.notices { board.state.notices = marks }
    }

    private func keep(_ session: Session) {
        if session.isArchived && !hasArchived {
            if sessions.removeValue(forKey: session.id) != nil { order.removeAll { $0 == session.id } }
        } else if sessions.updateValue(session, forKey: session.id) == nil {
            order.append(session.id)
        }
    }

    private func putSessions(into data: inout BoardData) {
        let all = order.compactMap { sessions[$0] }
        data.sessions = all.filter { !$0.isArchived }
        data.archived = hasArchived ? all.filter(\.isArchived) : nil
    }

    /// One that began before would miss what this one is for.
    private func startLoading() {
        guard let place, let tell else { return }
        loading?.cancel()
        meanwhile = []
        hasArchived = board.archivedNeeds > 0
        loads += 1
        loading = Task.detached { [client, token, timing, loads, hasArchived] in
            let result = await Self.load(with: hasArchived) { what, query in
                await client.send("GET", place, [what], query: query, token: token, limit: timing.answer)
            }
            tell.yield(.loaded(loads, result))
        }
    }

    private nonisolated static func load(
        with hasArchived: Bool, get: @escaping @Sendable (String, [String: String]) async -> Answer
    ) async -> Result<Loaded, NotLoaded> {
        async let categories = get("categories", [:])
        async let accounts = get("accounts", [:])
        async let troubles = get("forges", [:])
        async let looks = get("looks", [:])
        async let attention = get("attention", [:])
        // Also those that came while the app was closed, which the stream leaves out.
        async let notices = get("notices", [:])
        let list = await get("sessions", hasArchived ? ["archived": "1"] : [:])
        guard let sessions = list.json else { return .failure(NotLoaded(why: list)) }
        let mine = await categories
        guard let known = mine.json else { return .failure(NotLoaded(why: mine)) }
        return .success(
            Loaded(
                sessions: Session.list(from: sessions), categories: Categories(json: known),
                accounts: await accounts.json.map(Account.list(from:)),
                forgeTroubles: await troubles.json.map(ForgeTrouble.list(from:)), looks: await looks,
                attention: await attention, notices: await notices.json.map(NoticeList.init(json:))))
    }

    private func show(_ loaded: Loaded) async {
        guard let place else { return }
        loading = nil
        sessions = [:]
        order = []
        loaded.sessions.forEach(keep)
        // One change of the board, not one for each part.
        var next = board.state
        next.data.categories = loaded.categories
        if let accounts = loaded.accounts { next.data.accounts = accounts }
        if let troubles = loaded.forgeTroubles { next.data.forgeTroubles = troubles }
        switch loaded.looks {
        case .ok(let json): next.data.looks = PillLooks(json: json)
        case .refused(status: 404, _): next.data.looks = nil
        default: break
        }
        switch loaded.attention {
        case .ok(let json): next.data.attention = AttentionChoices(json: json)
        case .refused(status: 404, _): next.data.attention = AttentionChoices()
        default: break
        }
        putSessions(into: &next.data)
        lastHeard = board.clock()
        next.link = .connected
        next.dataAt = lastHeard
        board.connection = LiveBoard.Connection(
            collector: collector.fingerprint, client: client, address: place, token: token)
        board.state = next
        if let notices = loaded.notices { mark { $0.take(notices, now: board.clock()) } }
        let changes = meanwhile
        meanwhile = []
        changes.forEach(apply)
        mark { $0.look(at: sessions.filter { !$0.value.isArchived }) }
        await save()
    }

    /// The stream does not tell of accounts, but a session of a new one comes with it.
    private func askForAccount(of session: Session) {
        let isKnown = session.accountId.isEmpty || board.state.data.accounts.contains { $0.id == session.accountId }
        guard !isKnown, !isAskingForAccounts, let place, let tell else { return }
        isAskingForAccounts = true
        let known = board.state.data.accounts
        begin { [client, token, timing] in
            let answer = await client.send("GET", place, ["accounts"], token: token, limit: timing.answer)
            tell.yield(.accounts(answer.json.map(Account.list(from:)) ?? known))
        }
    }

    /// Again after a pause when there was no answer or a failure, until its task is cancelled.
    private func sayItFollows() async {
        while !Task.isCancelled {
            switch await follow(true, limit: timing.answer) {
            // An older collector answers 404, and one that has lost the stream meanwhile 409: then the
            // next stream says it again.
            case .ok, .nonsense: return
            case .refused(let status, _) where status < 500: return
            case .refused, .unreachable, .wrongKey, .notAllowed: try? await Task.sleep(for: timing.followAgain)
            }
        }
    }

    @discardableResult
    private func follow(_ does: Bool, limit: Duration) async -> Answer {
        guard let place else { return .unreachable }
        return await client.send(
            "PUT", place, ["following"], body: ["following": .bool(does)], token: token, limit: limit)
    }

    /// The connection is over, or about to be: what shows is from when something was last heard.
    private func pause(_ next: LinkState) async {
        board.connection = nil
        let wasLive = board.state.isLive
        say(next)
        if wasLive {
            board.state.dataAt = lastHeard
            await save()
        }
    }

    /// Nothing is drawn again for a try that ends as the one before it.
    private func say(_ link: LinkState) {
        if board.state.link != link { board.state.link = link }
    }

    private func save() async {
        guard let at = board.state.dataAt else { return }
        await board.copies.write(LastCopy(at: at, data: board.state.data), of: collector.fingerprint)
    }
}

extension Trouble {
    fileprivate init(_ why: Answer?) {
        self =
            switch why {
            case nil, .unreachable, .ok: .noAnswer
            case .wrongKey: .wrongKey
            case .notAllowed: .notAllowed
            case .nonsense: .refused
            case .refused(_, let refusal) where refusal.code == "others_off": .othersOff
            case .refused(_, let refusal) where refusal.code == "protocol_version": .otherVersion
            case .refused(let status, _) where status >= 500: .noAnswer  // it stops, or cannot now
            case .refused: .refused
            }
    }
}

/// What the stream says as it ends for good, as the answer to a request would say it.
private func noMore(_ code: String, _ primary: NamedCollector? = nil) -> Answer {
    var refusal = Refusal(json: ["error": .text(code)])
    refusal.primary = primary
    return .refused(status: 401, refusal)
}
