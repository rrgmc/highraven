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

/// The timeline of a session, read as turns: what it did for one prompt, from there until it rests, or until my
/// next prompt. The same rules as src/ui/data/SessionTurns.cpp.
struct SessionTurns {
    struct Turn: Hashable {
        var start: Instant
        /// How often it waited for me.
        var waits = 0
    }

    /// Oldest first.
    private(set) var turns: [Turn] = []
    /// The place in `turns` of each entry, newest first as they came. Nil before any turn.
    private(set) var turnOf: [Int?] = []
    /// Oldest first, one after the other.
    private(set) var spells: [Spell] = []
    /// The last turn goes on.
    private var isOpen = false
    private var spent = Spent.idle

    /// Of these entries of one session, newest first, as the collector gives them.
    init(_ entries: [Activity]) {
        for entry in entries.reversed() {
            if let time = entry.time, entry.changesState || (entry.kind == .stuck && isOpen) {
                change(entry, at: time)
            }
            // What is told after the end of a turn is of that turn too.
            turnOf.append(turns.indices.last)
        }
        turnOf.reverse()
    }

    private mutating func change(_ entry: Activity, at time: Instant) {
        let now = Spent(after: entry)
        let goesOn = entry.kind != .end && entry.state.isInTurn
        let isNew = goesOn && (!isOpen || entry.isMyPrompt)
        if isNew { turns.append(Turn(start: time)) }
        isOpen = goesOn
        if goesOn && now == .waiting && (isNew || spent != .waiting) { turns[turns.count - 1].waits += 1 }
        spent = now
        spend(time, now)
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
