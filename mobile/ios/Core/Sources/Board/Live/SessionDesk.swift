import Foundation
import Meaning
import Observation

/// Which session to open.
public struct SessionTarget: Hashable, Sendable {
    public var sessionId: String
    /// Nil for the one that shows.
    public var collector: Fingerprint?

    public init(_ sessionId: String, of collector: Fingerprint? = nil) {
        self.sessionId = sessionId
        self.collector = collector
    }
}

/// What the details show.
public struct OpenSession: Hashable, Sendable {
    public enum Found: Hashable, Sendable {
        /// Nobody has said yet.
        case looking
        case here
        /// The collector does not know it, or no more.
        case unknown
        /// It is of a collector that does not show now.
        case otherCollector
    }

    public var target: SessionTarget
    public var found: Found
    /// As it was last known, also when `found` says that it is there no more.
    public var session: Session? {
        didSet { if oldValue == nil { look = session?.seenUntil } }
    }
    /// When `session` was told. Nil for one of the last copy, whose times then do not go on.
    public var receivedAt: Instant?
    /// How far I had seen it when it was opened, which is a look too. Nil when I never looked.
    public private(set) var look: Instant?
    /// Nil until its first page is there.
    public var timeline: Timeline?
    /// The timeline's last request got no answer.
    public var timelineFailed = false
    public var isLoadingOlder = false

    public init(
        _ target: SessionTarget, found: Found = .looking, session: Session? = nil, receivedAt: Instant? = nil,
        timeline: Timeline? = nil
    ) {
        self.target = target
        self.found = found
        self.session = session
        self.look = session?.seenUntil
        self.receivedAt = receivedAt
        self.timeline = timeline
    }
}

/// The session whose details are open, kept up to date with the board, whatever shows it. In browse it is
/// the one that is selected.
@MainActor
@Observable
public final class SessionDesk {
    public private(set) var open: OpenSession?

    @ObservationIgnored private let board: any SessionBoard
    /// Between two requests for the same timeline: a busy session changes all the time.
    @ObservationIgnored private let rest: Duration
    @ObservationIgnored private let clock: () -> Instant
    @ObservationIgnored private let news = Signal()
    @ObservationIgnored private var tasks: [Task<Void, Never>] = []
    @ObservationIgnored private var older: Task<Void, Never>?
    /// What the board last had of it. What `refresh` was told is newer, so this only counts when it changes.
    @ObservationIgnored private var seen: Seen?
    /// Counts what was opened, so that nothing goes on for one that was closed and opened again.
    @ObservationIgnored private var turn = 0

    private struct Seen: Equatable {
        var isShown: Bool
        var isLive: Bool
        var isRemoved: Bool
        var copy: Session?
    }

    public convenience init(_ board: any SessionBoard) {
        self.init(board, rest: .seconds(2)) { .now }
    }

    init(_ board: any SessionBoard, rest: Duration, clock: @escaping () -> Instant) {
        self.board = board
        self.rest = rest
        self.clock = clock
    }

    /// The same one again changes nothing.
    public func open(_ target: SessionTarget) {
        if open?.target == target { return }
        close()
        open = OpenSession(target)
        news.clear()
        turn += 1
        watchBoard(for: target, turn: turn)
        tasks = [
            Task { [weak self, board] in
                for await _ in board.activity() { self?.news.set() }
            },
            Task { [weak self, news, rest] in
                while !Task.isCancelled {
                    await news.wait()
                    if Task.isCancelled { return }
                    await self?.refresh(target)
                    try? await Task.sleep(for: rest)
                }
            },
        ]
    }

    public func close() {
        for task in tasks { task.cancel() }
        older?.cancel()
        tasks = []
        older = nil
        seen = nil
        open = nil
    }

    /// The ID of the open one, where a list of `state` has it.
    public func selected(in state: BoardState) -> String? {
        guard let target = open?.target, isShown(target, in: state) else { return nil }
        return target.sessionId
    }

    /// Asks again, after the timeline got no answer.
    public func tryAgain() { news.set() }

    /// The timeline's next page, and more of them while they tell nothing, since a button that shows nothing
    /// seems broken.
    public func loadOlder() {
        guard let now = open, !now.isLoadingOlder, let more = now.timeline?.more, !more.isEmpty else { return }
        open?.isLoadingOlder = true
        older = Task { [weak self, board] in
            var before = more
            for page in 1...Self.olderPages {
                let read = await board.history(of: now.target.sessionId, before: before)
                if Task.isCancelled { return }
                guard let next = self?.take(read, before: before, of: now.target, isLast: page == Self.olderPages)
                else { return }
                before = next
            }
        }
    }

    /// At once, so that a long log is not read whole.
    private static let olderPages = 10

    /// Gives what to ask for next, or nil when that is enough.
    private func take(_ page: SessionHistory?, before: String, of target: SessionTarget, isLast: Bool) -> String? {
        var next: String?
        change(target) {
            // It can have begun anew meanwhile, and this page would not fit.
            if let page, let timeline = $0.timeline, timeline.more == before {
                let longer = timeline.withOlder(page)
                $0.timeline = longer
                let isSilent = longer.rows(in: .gmt).count == timeline.rows(in: .gmt).count
                if isSilent && !isLast && !longer.more.isEmpty { next = longer.more }
            }
            $0.timelineFailed = page == nil
            $0.isLoadingOlder = next != nil
        }
        return next
    }

    private func change(_ target: SessionTarget, _ how: (inout OpenSession) -> Void) {
        guard var changed = open, changed.target == target else { return }
        how(&changed)
        if changed != open { open = changed }
    }

    /// Takes each change of the board, for as long as this session is the open one.
    private func watchBoard(for target: SessionTarget, turn: Int) {
        guard open != nil, turn == self.turn else { return }
        let state = withObservationTracking {
            board.state
        } onChange: { [weak self] in
            // It is told before the change is made.
            Task { @MainActor in self?.watchBoard(for: target, turn: turn) }
        }
        take(state, for: target)
    }

    private func isShown(_ target: SessionTarget, in state: BoardState) -> Bool {
        target.collector == nil || state.collector?.fingerprint == target.collector
    }

    private func copy(of target: SessionTarget, in state: BoardState) -> Session? {
        state.data.sessions.first { $0.id == target.sessionId }
    }

    private func take(_ state: BoardState, for target: SessionTarget) {
        guard state.isLoaded else { return }
        let isShown = isShown(target, in: state)
        let now = Seen(
            isShown: isShown, isLive: state.isLive, isRemoved: state.link == .removed,
            copy: isShown ? copy(of: target, in: state) : nil)
        if now == seen { return }
        let before = seen
        seen = now
        guard isShown else {
            open = OpenSession(target, found: .otherCollector)
            return
        }
        if now.isRemoved {
            open = OpenSession(target, found: .unknown)
            return
        }
        change(target) {
            if $0.found == .otherCollector { $0 = OpenSession(target) }
            // One that is not there can be archived, so `refresh` asks.
            guard let session = now.copy, session != before?.copy else { return }
            $0.found = .here
            $0.session = session
            // How long ago the first one was told is not known, and `refresh` asks for it anew.
            $0.receivedAt = before?.copy == nil || !state.isLive ? nil : clock()
        }
        if state.isLive { news.set() }
    }

    private func refresh(_ target: SessionTarget) async {
        let before = board.state
        guard open?.target == target, before.isLive, isShown(target, in: before) else { return }
        let copy = copy(of: target, in: before)
        // The copy has no archived ones, and does not say since when it is as it is.
        if copy == nil || open?.receivedAt == nil {
            let answer = await board.session(target.sessionId)
            // The stream can have been quicker, and then what it said is newer.
            let after = board.state
            if isShown(target, in: after), self.copy(of: target, in: after) == copy {
                change(target) {
                    switch answer {
                    case .here(let session):
                        $0.found = .here
                        $0.session = session
                        $0.receivedAt = clock()
                    case .unknown: $0.found = .unknown
                    case .noAnswer: break
                    }
                }
            }
            if answer == .unknown { return }
        }
        let page = await board.history(of: target.sessionId, before: "")
        // Another collector can show by now, with a session of the same ID.
        guard isShown(target, in: board.state) else { return }
        change(target) {
            if let page { $0.timeline = ($0.timeline ?? Timeline()).withNewest(page) }
            $0.timelineFailed = page == nil
        }
    }
}
