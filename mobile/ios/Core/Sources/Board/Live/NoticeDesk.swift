import Meaning
import Observation

/// Whether this app may show notifications.
public enum NoticePermission: Hashable, Sendable, CaseIterable {
    case allowed
    /// The system has not asked yet. It asks only once.
    case canAsk
    /// Only the system's settings help now.
    case refused
}

/// A notice that the system shows, as far as one has to know it again.
public struct ShownNotice: Hashable, Sendable {
    public var collector: Fingerprint
    /// Empty for one that is about no session.
    public var sessionId: String
    public var kind: String
    /// The ID of the notice. 0 for one that an older version of this app has shown.
    public var noticeId: Int

    public init(collector: Fingerprint, sessionId: String, kind: String, noticeId: Int = 0) {
        self.collector = collector
        self.sessionId = sessionId
        self.kind = kind
        self.noticeId = noticeId
    }

    public init(_ notice: CollectorNotice) {
        self.init(
            collector: notice.collector, sessionId: notice.notice.sessionId, kind: notice.notice.kind,
            noticeId: notice.notice.id)
    }

    /// There is one for each session of each collector.
    public var id: String { "\(collector.text)/\(sessionId)" }
}

/// The notifications of the system, as the desk needs them.
@MainActor
public protocol NoticeSystem: AnyObject {
    /// In the place of the one with the same `ShownNotice.id`.
    func show(_ notice: CollectorNotice) async

    /// Those that nobody has taken away yet, also from an earlier run of the app.
    func shown() async -> [ShownNotice]

    /// By their `ShownNotice.id`.
    func takeBack(_ ids: [String])
}

/// Shows the notices of the shown collector, each wait once and one for each session, and takes them back
/// when their matter is settled or I acted on them at another device (docs/mobile.md, "Notifications"). Only while the app is open, as nothing
/// else brings notices or tells what is settled.
@MainActor
public final class NoticeDesk {
    private struct Arrived {
        var notice: CollectorNotice
        /// It came before the board was loaded, as those do that a lost connection missed.
        var isLate: Bool
    }

    private let board: any SessionBoard
    private let collectors: CollectorList
    private let memory: NoticeMemory
    private let system: any NoticeSystem
    /// Between two looks at what is settled: a busy session changes all the time.
    private let rest: Duration
    private let news = Signal()
    private var arrived: [Arrived] = []
    /// How many wait for the board. For the tests.
    var waitingCount: Int { arrived.count }
    /// Of what this run has shown, by its ID. The system may not say yet that a newer one took the place.
    private var latest: [String: ShownNotice] = [:]
    /// The IDs of the notices that I acted on at some device, as each collector said.
    private var handled: [Fingerprint: Set<Int>] = [:]
    /// The IDs of failed checks that no status told of when they came: of a tag, or of a check that is not
    /// required. So no status says either when they are over.
    private var untold: Set<String> = []
    private var hasBegun = false

    public convenience init(
        board: any SessionBoard, collectors: CollectorList, memory: NoticeMemory, system: any NoticeSystem
    ) {
        self.init(board: board, collectors: collectors, memory: memory, system: system, rest: .seconds(1))
    }

    init(
        board: any SessionBoard, collectors: CollectorList, memory: NoticeMemory, system: any NoticeSystem,
        rest: Duration
    ) {
        self.board = board
        self.collectors = collectors
        self.memory = memory
        self.system = system
        self.rest = rest
    }

    /// From then on, for as long as the app runs. Again changes nothing.
    public func follow() {
        if hasBegun { return }
        hasBegun = true
        let notices = board.notices()
        Task { [weak self] in
            for await news in notices { self?.take(news) }
        }
        collectors.onChange { [news] in news.set() }
        watchBoard()
        // One thing after the other, so that nothing is taken back while a newer one takes its place.
        Task { [weak self, news, rest] in
            while self != nil {
                await self?.showArrived()
                await self?.takeBackSettled()
                try? await Task.sleep(for: rest)
                await news.wait()
            }
        }
    }

    private func watchBoard() {
        withObservationTracking {
            _ = board.state
        } onChange: { [weak self] in
            Task { @MainActor in
                self?.news.set()
                self?.watchBoard()
            }
        }
    }

    private func take(_ told: CollectorNews) {
        switch told {
        case .notice(let notice): arrived.append(Arrived(notice: notice, isLate: !board.state.isLive))
        case .handled(let notices, let collector):
            handled[collector, default: []].formUnion(notices)
            arrived.removeAll { $0.notice.collector == collector && notices.contains($0.notice.notice.id) }
        }
        news.set()
    }

    private func showArrived() async {
        let state = board.state
        // What was missed is often settled already, and only the loaded board says so.
        guard state.isLive, !arrived.isEmpty else { return }
        let next = arrived
        arrived = []
        var newest: [String: CollectorNotice] = [:]
        var order: [String] = []
        var waits: [String] = []
        for one in next {
            let wait = one.notice.wait
            guard one.notice.collector == state.collector?.fingerprint, !memory.wasShown(wait), !waits.contains(wait)
            else { continue }
            waits.append(wait)
            let about = ShownNotice(one.notice)
            if one.isLate && isSettled(about, in: state) { continue }
            order.removeAll { $0 == about.id }
            order.append(about.id)
            newest[about.id] = one.notice
        }
        for notice in order.compactMap({ newest[$0] }) {
            let about = ShownNotice(notice)
            latest[about.id] = about
            untold.remove(about.id)
            if about.kind == "ci_failed" && isSettled(about, in: state) { untold.insert(about.id) }
            await system.show(notice)
        }
        // First shown, then remembered: twice is better than never, and takes its own place.
        if !waits.isEmpty { memory.setShown(waits) }
    }

    private func takeBackSettled() async {
        guard collectors.state.isLoaded else { return }
        let shown = await system.shown()
        let state = board.state
        let over = shown.filter {
            let one = latest[$0.id] ?? $0
            if collectors.state[one.collector] == nil { return true }
            if handled[one.collector]?.contains(one.noticeId) == true { return true }
            // An archived session is over in any case.
            let isKept = untold.contains(one.id) && state.data.session(one.sessionId) != nil
            return state.isLive && !isKept && isSettled(one, in: state)
        }.map(\.id)
        for id in over {
            latest[id] = nil
            untold.remove(id)
        }
        if !over.isEmpty { system.takeBack(over) }
    }

    /// By what `state` says, which knows only its own collector's.
    private func isSettled(_ notice: ShownNotice, in state: BoardState) -> Bool {
        notice.collector == state.collector?.fingerprint && !notice.sessionId.isEmpty
            && Meaning.isSettled(notice.kind, state.data.session(notice.sessionId))
    }
}

extension CollectorNotice {
    /// What it tells of, the same whichever collector tells it. An ID alone can come again, from a
    /// collector that has lost its database.
    fileprivate var wait: String {
        notice.waitEventId.isEmpty
            ? "\(collector.text)#\(notice.id)#\(notice.time?.text ?? "")" : notice.waitEventId
    }
}
