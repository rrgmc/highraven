import Meaning
import Observation

/// A change of one session, on the collector that showed it when it was asked for.
public struct AskedChange: Hashable, Sendable {
    public var collector: Fingerprint
    public var collectorName: String
    public var sessionId: String
    public var title: String
    public var change: SessionChange
    /// What takes it back. Only for what can take the session out of the view, as by accident.
    public var undo: SessionChange?

    public init(
        collector: Fingerprint, collectorName: String, sessionId: String, title: String, change: SessionChange,
        undo: SessionChange? = nil
    ) {
        self.collector = collector
        self.collectorName = collectorName
        self.sessionId = sessionId
        self.title = title
        self.change = change
        self.undo = undo
    }
}

extension SessionChange {
    /// What takes it back from `session`, which it is made of.
    fileprivate func undo(of session: Session, _ choices: AttentionChoices) -> SessionChange? {
        switch self {
        case .archive(true): return .archive(false)
        case .setAside(.some): return .setAside(nil)
        // Another level would begin anew, so it would not be as before.
        case .setLevel(let level, _):
            guard session.attention == nil, let usual = choices.level(""), usual.id != level else { return nil }
            return .setLevel(usual.id)
        default: return nil
        }
    }
}

/// How a change ended.
public struct ChangeResult: Hashable, Sendable, Identifiable {
    /// The same can happen twice.
    public let id: Int
    public let asked: AskedChange
    public let answer: ChangeAnswer

    /// What takes it back, once it was made.
    public var undo: SessionChange? { answer == .done ? asked.undo : nil }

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

/// Archives sessions, sets them aside, and sets their categories, levels, switches and titles. It changes nothing by itself:
/// the board does when the collector says so. Nothing is tried again or kept for later.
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
        let state = board.state
        guard let collector = state.collector else { return }
        // What it is called once that is made, so that the message has the title that one sees.
        var title = session.title
        if case .setTitle(let new) = change { title = new ?? session.originalTitle }
        start(
            AskedChange(
                collector: collector.fingerprint, collectorName: collector.name, sessionId: session.id,
                title: title, change: change, undo: change.undo(of: session, state.data.attention)))
    }

    public func undo(_ result: ChangeResult) {
        guard let undo = result.undo else { return }
        var asked = result.asked
        (asked.change, asked.undo) = (undo, nil)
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
        case .setLevel(let level, let note):
            guard let session = state.data.session(sessionId) else { return true }
            // One with the default level says none.
            let isDefault = state.data.attention.level("")?.id == level
            return isDefault
                ? session.attention == nil
                : session.level == level && (note == nil || session.attention?.note == note)
        case .setSwitch(let id, let isOn):
            return state.data.session(sessionId).map { $0.switches.contains(id) == isOn } ?? true
        case .setTitle(let title):
            guard let session = state.data.session(sessionId) else { return true }
            return title.map { $0 == session.title } ?? !session.isRenamed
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
