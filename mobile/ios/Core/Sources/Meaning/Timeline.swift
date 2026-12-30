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

    /// Newest first: what happened, without the plain changes of state, below the heading of each day. A line
    /// stands above what I had seen by `look`, which is nil when I never looked.
    public func rows(in zone: TimeZone, look: Instant? = nil) -> [Row] {
        let read = SessionTurns(entries)
        // A day also has a heading when it has only turns that say nothing.
        var days: [LocalDate: (day: Day, entries: [Row.Entry])] = [:]
        func change(_ time: Instant, _ how: (inout (day: Day, entries: [Row.Entry])) -> Void) {
            let date = LocalDate(time, in: zone)
            how(&days[date, default: (Day(date: date), [])])
        }
        for one in happened(read, in: zone, look: look) {
            change(one.entry.time.orOldest) { $0.entries.append(one) }
        }
        for turn in read.turns {
            change(turn.start) {
                $0.day.turns += 1
                $0.day.waits += turn.waits
            }
        }

        var rows: [Row] = []
        let dates = days.keys.sorted(by: >)
        func isSeen(_ one: Row.Entry) -> Bool { look.map { one.entry.time.orOldest <= $0 } ?? false }
        // The line stands once, and only below something new.
        var hasLine = look == nil || (dates.lazy.compactMap { days[$0]?.entries.first }.first).map(isSeen) ?? true
        func addLine(before one: Row.Entry) {
            if hasLine || !isSeen(one) { return }
            hasLine = true
            rows.append(.look)
        }
        for date in dates {
            guard let (its, entries) = days[date] else { continue }
            var day = its
            day.spells = read.spells.between(date.start(in: zone), date.adding(days: 1).start(in: zone))
            day.isFirst = date == dates.first
            day.isPartial = !more.isEmpty && date == dates.last
            if let first = entries.first { addLine(before: first) }
            rows.append(.day(day))
            for one in entries {
                addLine(before: one)
                rows.append(.entry(one))
            }
        }
        return rows
    }

    /// Newest first.
    private func happened(_ read: SessionTurns, in zone: TimeZone, look: Instant?) -> [Row.Entry] {
        var rows: [Row.Entry] = []
        /// The turn whose summary is there. Nil inside is before any turn.
        var summed: Int??
        for (at, telling) in entries.telling.enumerated() where telling.isTold {
            let entry = entries[at]
            guard let time = entry.time else { continue }
            if entry.kind == .summary {
                // The newest one of a turn says what the ones before it said.
                if let summed, summed == read.turnOf[at] { continue }
                summed = .some(read.turnOf[at])
            }
            if entry.kind == .steps, let newer = rows.last?.entry, newer.kind == .steps, let its = newer.time,
                LocalDate(its, in: zone) == LocalDate(time, in: zone),
                look.map({ (its <= $0) == (time <= $0) }) ?? true
            {
                rows[rows.count - 1].entry.steps = entry.steps + newer.steps
                continue
            }
            rows.append(Row.Entry(entry: entry, waited: telling.waited))
        }
        // A clock that was set back can bring a day twice. What has the same time keeps its order.
        return rows.sorted { $0.entry.time.orOldest > $1.entry.time.orOldest }
    }

    /// The heading of a day, with how the session spent it.
    public struct Day: Hashable, Sendable {
        public let date: LocalDate
        public fileprivate(set) var spells: [Spell] = []
        public fileprivate(set) var turns = 0
        public fileprivate(set) var waits = 0
        /// More of it can be loaded.
        public fileprivate(set) var isPartial = false
        /// The newest one explains the colors.
        public fileprivate(set) var isFirst = false

        fileprivate init(date: LocalDate) { self.date = date }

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
        case entry(Entry)
        /// All above it is new since I last looked.
        case look

        /// Something that happened. Steps that were finished one after the other are one, that of the newest.
        public struct Entry: Hashable, Sendable {
            public fileprivate(set) var entry: Activity
            /// Of a question: how many seconds until it was answered. Nil when that is not known, or not over.
            public fileprivate(set) var waited: Int?
        }

        /// The same for as long as the row stands for the same thing, and no other row has it.
        public var id: String {
            switch self {
            case .day(let day): "d:\(day.date)"
            case .entry(let one): "e:" + one.entry.cursor
            case .look: "look"
            }
        }
    }
}

/// In seconds. A longer one is cut out of the strip of a day.
let longRest = 5 * 60

extension Activity {
    public var changesState: Bool { kind == .state || kind == .start || kind == .end }

    /// What it says besides its heading: a summary, a question, the steps, or what a notice was about.
    public func longText(in zone: TimeZone) -> String {
        if !summary.isEmpty { return oneLine(summary) }
        if kind == .steps { return oneLine(steps.joined(separator: ", ")) }
        let asked = Texts.asked(reason: reason, question: question)
        if !asked.isEmpty { return oneLine(asked) }
        if kind == .need && !tool.isEmpty { return Texts.activity(self, in: zone) }
        // As it was then, so a limit says when it is over.
        if let failure { return Texts.failure(failure, now: time.orOldest, in: zone) }
        return Texts.reason(status)
    }

    /// What it says in the timeline of its session.
    public func timelineText(in zone: TimeZone) -> String {
        switch kind {
        case .state: return Texts.state(self)
        case .summary: return oneLine(summary)
        case .notice:
            let why = oneLine(Texts.reason(status))
            let what = NoticeText.state(kind: detail, reason: reason)
            return why.isEmpty ? what : "\(what): \(why)"
        default: return oneLine(Texts.activity(self, in: zone))
        }
    }
}
