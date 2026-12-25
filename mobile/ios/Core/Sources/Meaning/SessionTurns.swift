/// How a session spends its time, as its timeline shows it.
public enum Spent: String, CaseIterable, Sendable {
    case working
    /// For me: a question, an approval or an error.
    case waiting
    /// Also possibly stuck, and while only CI runs.
    case idle
    /// It was not open.
    case away

    var isRest: Bool { self == .idle || self == .away }
}

/// A stretch of time that was spent in one way.
public struct Spell: Hashable, Sendable {
    public var from: Instant
    /// Nil while it goes on.
    public var to: Instant?
    public var spent: Spent

    public init(from: Instant, to: Instant?, spent: Spent) {
        self.from = from
        self.to = to
        self.spent = spent
    }
}

/// What a session did for one prompt: from there until it rests, or until my next prompt.
public struct SessionTurn: Hashable, Sendable {
    public var start: Instant
    /// Nil while it goes on.
    public var end: Instant?
    /// As of its last change: "working" or "needs input" while it goes on.
    public var last: Activity
    /// While it goes on: since when it is so, and how it spends that time, which is not counted yet.
    public var since: Instant
    public var spent: Spent
    public var workedSeconds = 0
    public var waitedSeconds = 0
    public var waits = 0
    /// It began before the first entry, so its times say too little.
    public var isCut = false
    /// Oldest first, without the one that ended it. Never empty.
    public var entries: [Activity] = []

    public var goesOn: Bool { end == nil }

    /// Whether opening it shows more than it says by itself.
    public var canOpen: Bool { entries.count > 1 }

    var cursor: String { entries.first?.cursor ?? "" }

    mutating func count(until time: Instant) {
        let seconds = max(0, since.seconds(to: time))
        switch spent {
        case .working: workedSeconds += seconds
        case .waiting: waitedSeconds += seconds
        case .idle, .away: break
        }
    }
}

/// The timeline of a session, read as turns: the same rules as src/ui/data/SessionTurns.cpp.
struct SessionTurns {
    enum Item {
        case turn(SessionTurn)
        /// Something outside of any turn: a start, an end.
        case moment(Activity, at: Instant)

        var time: Instant {
            switch self {
            case .turn(let turn): turn.start
            case .moment(_, let time): time
            }
        }

        var turn: SessionTurn? { if case .turn(let turn) = self { turn } else { nil } }

        var cursor: String {
            switch self {
            case .turn(let turn): turn.cursor
            case .moment(let entry, _): entry.cursor
            }
        }
    }

    /// Oldest first.
    private(set) var items: [Item] = []
    /// Oldest first, one after the other.
    private(set) var spells: [Spell] = []
    /// The last turn, and its place.
    private var turn: SessionTurn?
    private var place = 0

    /// Of these entries of one session, newest first, as the collector gives them.
    init(_ entries: [Activity]) {
        for entry in entries.reversed() {
            if let time = entry.time { read(entry, at: time) }
        }
        keepTurn()
    }

    private var isOpen: Bool { turn?.goesOn == true }

    private mutating func keepTurn() {
        if let turn { items[place] = .turn(turn) }
    }

    private mutating func read(_ entry: Activity, at time: Instant) {
        if entry.changesState || (entry.kind == .stuck && isOpen) {
            change(entry, at: time)
        } else if turn != nil {
            turn?.entries.append(entry)  // also what is told after its end
        } else {
            items.append(.moment(entry, at: time))
        }
    }

    private mutating func change(_ entry: Activity, at time: Instant) {
        let isFirst = spells.isEmpty
        let spent = Spent(after: entry)
        if isOpen { turn?.count(until: time) }
        spend(time, spent)

        let goesOn = entry.kind != .end && entry.state.isInTurn
        if isOpen && (!goesOn || entry.isMyPrompt) { turn?.end = time }
        if goesOn {
            if !isOpen {
                keepTurn()
                var new = SessionTurn(start: time, last: entry, since: time, spent: spent)
                new.isCut = isFirst && entry.from?.isInTurn == true && !entry.isMyPrompt
                turn = new
                place = items.count
                items.append(.turn(new))
            }
            if spent == .waiting && (turn?.entries.isEmpty == true || turn?.spent != .waiting) { turn?.waits += 1 }
            turn?.last = entry
            turn?.since = time
            turn?.spent = spent
            turn?.entries.append(entry)
        }
        if entry.kind == .start || entry.kind == .end { items.append(.moment(entry, at: time)) }
    }

    private mutating func spend(_ time: Instant, _ spent: Spent) {
        if let last = spells.indices.last {
            if spells[last].spent == spent { return }
            spells[last].to = time
        }
        spells.append(Spell(from: time, to: nil, spent: spent))
    }
}

extension SessionState {
    /// The turn goes on, or waits for me.
    fileprivate var isInTurn: Bool {
        switch self {
        case .working, .background, .needsInput, .error: true
        case .finished, .idle, .ended, .unknown: false
        }
    }
}

extension Spent {
    /// As the collector counts it (docs/collector.md, "Working time").
    fileprivate init(after entry: Activity) {
        self =
            switch (entry.kind, entry.state) {
            case (.stuck, _): .idle
            case (.end, _), (_, .ended): .away
            case (_, .working): .working
            case (_, .background): entry.subagents > 0 || entry.background ? .working : .idle
            case (_, .needsInput), (_, .error): .waiting
            case (_, .finished), (_, .idle), (_, .unknown): .idle
            }
    }
}

extension [Spell] {
    /// From the first to the last work or wait between these two, cut to them.
    func between(_ from: Instant, _ to: Instant) -> [Spell] {
        let inside = compactMap { spell -> Spell? in
            guard spell.from < to, spell.to.map({ $0 > from }) ?? true else { return nil }
            return Spell(from: Swift.max(spell.from, from), to: spell.to.map { Swift.min($0, to) }, spent: spell.spent)
        }
        guard let first = inside.firstIndex(where: { !$0.spent.isRest }),
            let last = inside.lastIndex(where: { !$0.spent.isRest })
        else { return [] }
        return Array(inside[first...last])
    }
}
