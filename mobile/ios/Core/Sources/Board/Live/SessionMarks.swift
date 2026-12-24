import Meaning
import Observation

/// A change of one session, on the collector that showed it when it was asked for.
public struct AskedChange: Hashable, Sendable {
    public var collector: Fingerprint
    public var collectorName: String
    public var sessionId: String
    public var title: String
    public var change: SessionChange

    public init(
        collector: Fingerprint, collectorName: String, sessionId: String, title: String, change: SessionChange
    ) {
        self.collector = collector
        self.collectorName = collectorName
        self.sessionId = sessionId
        self.title = title
        self.change = change
    }
}

/// How a change ended.
public struct ChangeResult: Hashable, Sendable, Identifiable {
    /// The same can happen twice.
    public let id: Int
    public let asked: AskedChange
    public let answer: ChangeAnswer

    /// What takes it back. Only for what can take the session out of the view, as by accident.
    public var undo: SessionChange? {
        guard answer == .done else { return nil }
        return switch asked.change {
        case .archive(true): .archive(false)
        case .setAside(.some): .setAside(nil)
        default: nil
        }
    }

    /// Whether it can be offered: only on the collector where the session was changed.
    public func canUndo(on board: BoardState) -> Bool {
        undo != nil && board.collector?.fingerprint == asked.collector
    }
}

public struct MarksState: Hashable, Sendable {
    /// One at a time for each session.
    public var underWay: [AskedChange] = []
    /// The last one, until it was said.
    public var result: ChangeResult?

    public func change(of sessionId: String, on collector: Fingerprint?) -> SessionChange? {
        underWay.first { $0.collector == collector && $0.sessionId == sessionId }?.change
    }
}

/// Archives sessions, sets them aside and sets their categories. It changes nothing by itself: the board
/// does when the collector says so. Nothing is tried again or kept for later.
@MainActor
@Observable
public final class SessionMarks {
    public private(set) var state = MarksState()

    @ObservationIgnored private let board: any SessionBoard
    /// An archived session is not on the board, so whoever shows one has to ask for it again.
    @ObservationIgnored private let onChanged: () -> Void
    /// How long to wait for the board to show what was made, as something newer can have come instead.
    @ObservationIgnored private let patience: Duration
    @ObservationIgnored private var count = 0

    public convenience init(_ board: any SessionBoard, onChanged: @escaping () -> Void = {}) {
        self.init(board, patience: .seconds(5), onChanged: onChanged)
    }

    init(_ board: any SessionBoard, patience: Duration, onChanged: @escaping () -> Void = {}) {
        self.board = board
        self.patience = patience
        self.onChanged = onChanged
    }

    /// What is on its way for a session of the collector that shows.
    public func underWay(_ sessionId: String) -> SessionChange? {
        // Most of the time there is nothing, and then no row has to look at the board.
        state.underWay.isEmpty ? nil : state.change(of: sessionId, on: board.state.collector?.fingerprint)
    }

    /// Without a connection it says so at once.
    public func change(_ session: Session, _ change: SessionChange) {
        guard let collector = board.state.collector else { return }
        start(
            AskedChange(
                collector: collector.fingerprint, collectorName: collector.name, sessionId: session.id,
                title: session.title, change: change))
    }

    public func undo(_ result: ChangeResult) {
        guard let undo = result.undo else { return }
        var asked = result.asked
        asked.change = undo
        start(asked)
    }

    /// It was said, and is not said again.
    public func said(_ result: ChangeResult) {
        if state.result?.id == result.id { state.result = nil }
    }

    private func start(_ asked: AskedChange) {
        guard state.change(of: asked.sessionId, on: asked.collector) == nil else { return }
        state.underWay.append(asked)
        state.result = nil
        Task {
            let before = board.state
            let answer = await board.change(asked.sessionId, of: asked.collector, asked.change)
            if answer == .done {
                await board.wait(atMost: patience) { asked.shows(in: $0, before: before) }
                onChanged()
            }
            count += 1
            state.underWay.removeAll { $0 == asked }
            state.result = ChangeResult(id: count, asked: asked, answer: answer)
        }
    }
}

extension AskedChange {
    /// Whether the board shows what was asked for, or will not.
    fileprivate func shows(in state: BoardState, before: BoardState) -> Bool {
        guard state.collector?.fingerprint == collector, state.isLive else { return true }
        switch change {
        case .archive(let isArchived):
            return state.data.sessions.contains { $0.id == sessionId } != isArchived
        case .setCategory(let category):
            // An archived one is seldom on the board.
            guard let session = state.data.session(sessionId), before.data.session(sessionId) != nil else {
                return true
            }
            return session.category.chosen == category
        case .setAside(let wait):
            return state.data.session(sessionId).map { $0.isSetAside == (wait != nil) } ?? true
        }
    }
}

extension SessionBoard {
    /// Until the board is so, or the time is over.
    fileprivate func wait(atMost limit: Duration, until isSo: @escaping (BoardState) -> Bool) async {
        let changed = Signal()
        var isOver = false
        let end = Task {
            try? await Task.sleep(for: limit)
            isOver = true
            changed.set()
        }
        while !isOver {
            let state = withObservationTracking {
                self.state
            } onChange: {
                // It is told before the change is made.
                Task { @MainActor in changed.set() }
            }
            if isSo(state) { break }
            await changed.wait()
        }
        end.cancel()
    }
}
