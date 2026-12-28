import Foundation

/// A session's timeline as far as it was loaded, newest first.
public struct Timeline: Hashable, Sendable {
    public private(set) var entries: [Activity]
    /// The `before` of the page after the last one here; empty when there is none.
    public private(set) var more: String
    /// Of the newest page.
    public private(set) var history: SessionHistory

    public init(entries: [Activity] = [], more: String = "", history: SessionHistory = SessionHistory()) {
        self.entries = entries
        self.more = more
        self.history = history
    }

    /// The newest page, asked for again. What is older than its last entry stays, when the two still
    /// meet. What was there and is not in the page is gone: a late event writes the entries anew.
    public func withNewest(_ newest: SessionHistory) -> Timeline {
        let fresh = newest.page.entries.distinct(by: \.cursor)
        let older = entries.older(than: fresh, more: newest.page.more)
        return Timeline(entries: fresh + older, more: older.isEmpty ? newest.page.more : more, history: newest)
    }

    /// The page that `more` asked for.
    public func withOlder(_ older: SessionHistory) -> Timeline {
        var history = history
        history.page.logStart = older.page.logStart ?? history.page.logStart
        history.isStartCut = older.isStartCut
        return Timeline(
            entries: (entries + older.page.entries).distinct(by: \.cursor), more: older.page.more, history: history)
    }

    /// The log begins after the session did, and everything that it has is here.
    public var isCut: Bool { more.isEmpty && history.isStartCut }

    /// Newest first: a row for each turn, which opens into its entries when its ID is in `open`. A line stands
    /// above what I had seen by `look`, which is nil when I never looked.
    public func rows(in zone: TimeZone, open: Set<String> = [], look: Instant? = nil) -> [Row] {
        let read = SessionTurns(entries)
        let isComplete = more.isEmpty
        var rows: [Row] = []
        var days: Set<LocalDate> = []
        // The last one, whose turns are still counted, and its place.
        var heading: (day: Day, place: Int)?
        // The rest, from here on.
        var isSeen = false
        func keepHeading() { if let heading { rows[heading.place] = .day(heading.day) } }

        for (at, item) in read.items.enumerated().reversed() {
            // It belongs to a turn whose beginning is not loaded yet.
            if !isComplete, case .moment(let entry, _) = item, !entry.changesState { continue }
            // A turn that went on after the look is new as a whole.
            if let look, !isSeen, item.newest <= look {
                isSeen = true
                if !rows.isEmpty { rows.append(.look) }
            }
            let date = LocalDate(item.time, in: zone)
            if heading?.day.date != date {
                keepHeading()
                let day = Day(
                    date: date,
                    // A clock that was set back can bring a day twice.
                    key: days.insert(date).inserted ? "d:\(date)" : "d:\(date) \(item.cursor)",
                    spells: read.spells.between(date.start(in: zone), date.adding(days: 1).start(in: zone)),
                    isFirst: heading == nil)
                heading = (day, rows.count)
                rows.append(.day(day))
            }
            switch item {
            case .moment(let entry, _): rows.append(.moment(entry))
            case .turn(let turn):
                heading?.day.turns += 1
                heading?.day.waits += turn.waits
                let isOpen = turn.canOpen && open.contains(Row.turnKey(turn))
                rows.append(.turn(turn, lines: turn.lines(in: zone), isOpen: isOpen))
                if isOpen { rows += entryRows(of: turn) }
                // Of two turns with nothing between them.
                if at > 0, let rested = read.items[at - 1].turn?.end {
                    let seconds = rested.seconds(to: turn.start)
                    if seconds >= longRest { rows.append(.idle(seconds: seconds, key: "i:" + turn.cursor)) }
                }
            }
        }
        heading?.day.isPartial = !isComplete
        keepHeading()
        return rows
    }

    private func entryRows(of turn: SessionTurn) -> [Row] {
        turn.entries.indices.map { at in
            let entry = turn.entries[at]
            let until = turn.entries[(at + 1)...].first { $0.kind == .state }?.time ?? turn.end
            guard entry.kind == .state, let since = entry.time, let until else { return .entry(entry, lasted: nil) }
            return .entry(entry, lasted: max(0, since.seconds(to: until)))
        }
    }

    /// The heading of a day, with how the session spent it.
    public struct Day: Hashable, Sendable {
        public var date: LocalDate
        fileprivate var key: String
        public fileprivate(set) var spells: [Spell]
        public fileprivate(set) var turns = 0
        public fileprivate(set) var waits = 0
        /// More of it can be loaded.
        public fileprivate(set) var isPartial = false
        /// The newest one explains the colors.
        public fileprivate(set) var isFirst: Bool

        public var goesOn: Bool { spells.last.map { $0.to == nil } ?? false }

        /// The same, with one that goes on until now, or until the end of the day.
        public func spells(until now: Instant, in zone: TimeZone) -> [Spell] {
            guard goesOn, var last = spells.last else { return spells }
            // The clock of the session's computer can be ahead.
            last.to = max(last.from, min(now, date.adding(days: 1).start(in: zone)))
            return spells.dropLast() + [last]
        }
    }

    public enum Row: Hashable, Sendable, Identifiable {
        case day(Day)
        /// With what happened in it.
        case turn(SessionTurn, lines: [TimelineLine], isOpen: Bool)
        /// One entry of the turn above, which is open, with how many seconds that state lasted. Nil while it
        /// goes on, and for what is no state.
        case entry(Activity, lasted: Int?)
        /// A long rest between two turns.
        case idle(seconds: Int, key: String)
        /// All above it is new since I last looked.
        case look
        /// Something outside of any turn: a start, an end.
        case moment(Activity)

        /// The same for as long as the row stands for the same thing, and no other row has it.
        public var id: String {
            switch self {
            case .day(let day): day.key
            case .turn(let turn, _, _): Self.turnKey(turn)
            case .entry(let entry, _): "e:" + entry.cursor
            case .idle(_, let key): key
            case .look: "look"
            case .moment(let entry): "m:" + entry.cursor
            }
        }

        fileprivate static func turnKey(_ turn: SessionTurn) -> String { "t:" + turn.cursor }
    }
}

extension SessionTurns.Item {
    /// When the last of it happened, its end too.
    fileprivate var newest: Instant {
        switch self {
        case .moment(let entry, _): entry.time.orOldest
        case .turn(let turn): max((turn.entries.last?.time).orOldest, turn.end.orOldest)
        }
    }
}

/// In seconds. A shorter rest shows only as the time between two turns.
let longRest = 5 * 60

extension Activity {
    public var changesState: Bool { kind == .state || kind == .start || kind == .end }

    /// What it says besides its heading: a summary, a question, or what a notice was about.
    public var longText: String {
        if !summary.isEmpty { return oneLine(summary) }
        let asked = Texts.asked(reason: reason, question: question)
        return asked.isEmpty ? Texts.reason(status) : asked
    }

    /// The same in the timeline, where a question and a failure are in the heads of their own entries. What a
    /// detail says is all in its head.
    public var moreInTimeline: String {
        switch kind {
        case .need, .steps, .pull, .tag, .compact: ""
        default: question.isEmpty && reason.isEmpty && failure == nil ? longText : ""
        }
    }
}
