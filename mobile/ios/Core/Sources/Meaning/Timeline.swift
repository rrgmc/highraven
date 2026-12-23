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

    public func rows(in zone: TimeZone) -> [Row] {
        var rows: [Row] = []
        // A clock that was set back can bring a day twice.
        var headings = DayHeadings(zone: zone)
        // The newest is first, so what came after an entry is before it here.
        var end: Activity?
        for entry in entries {
            if let (day, key) = headings.heading(before: entry) { rows.append(.day(day, key: key)) }
            var lasted: Int?
            if entry.kind == .state, let since = entry.time, let until = end?.time {
                lasted = max(0, since.seconds(to: until))
            }
            rows.append(.entry(entry, lasted: lasted))
            if entry.changesState { end = entry }
        }
        return rows
    }

    public enum Row: Hashable, Sendable, Identifiable {
        case day(LocalDate, key: String)
        /// With how many seconds that state lasted. Nil while it goes on, and for what is no state.
        case entry(Activity, lasted: Int?)

        /// The same for as long as the row stands for the same thing, and no other row has it.
        public var id: String {
            switch self {
            case .day(_, let key): key
            case .entry(let entry, _): "e:" + entry.cursor
            }
        }
    }
}

extension Activity {
    public var changesState: Bool { kind == .state || kind == .start || kind == .end }

    /// What it says besides its heading: a summary, a question, or what a notice was about.
    public var longText: String {
        if !summary.isEmpty { return summary }
        let asked = Texts.asked(reason: reason, question: question)
        return asked.isEmpty ? Texts.reason(status) : asked
    }
}
