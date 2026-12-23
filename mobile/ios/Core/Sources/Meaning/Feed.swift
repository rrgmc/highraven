import Foundation

/// The settings of a view of the activity or of the notifications, in the format of the desktop's panels.
public struct FeedSettings: Hashable, Sendable {
    /// The columns that a form offers, in its order.
    public static let columnsOffered = [GroupLevel.machine, .account]

    public var filter = SessionFilter()
    /// What a line says beside the project.
    public var columns: [GroupLevel] = []
    /// As it was read. What only a newer version knows of it is written back.
    public private(set) var stored: JSONObject = [:]

    public init() {}

    public init(json: JSONObject) {
        filter = SessionFilter(json: json.object("filter"))
        columns = GroupLevel.levels(json.texts("columns"))
        stored = json
    }

    public mutating func setColumn(_ level: GroupLevel, isShown: Bool) {
        columns = Self.columnsOffered.filter { $0 == level ? isShown : columns.contains($0) }
    }

    public var json: JSONObject {
        var json = stored
        json["filter"] = filter.json(over: stored.object("filter")).nonEmpty
        // What was not changed stays as a newer version wrote it, with the names that are not known here.
        if columns != FeedSettings(json: stored).columns {
            json["columns"] = columns.isEmpty ? nil : .texts(columns.map(\.rawValue))
        }
        return json
    }
}

/// What a view asks the collector for, which applies the filter: a page is no use when half of it goes.
public struct FeedQuery: Hashable, Sendable {
    public var filter: SessionFilter
    public var onlyNotices: Bool

    public init(filter: SessionFilter = SessionFilter(), onlyNotices: Bool = false) {
        self.filter = filter
        self.onlyNotices = onlyNotices
    }

    /// As the desktop sends it, without what says nothing.
    public var parameters: [String: String] {
        var parameters: [String: String] = [:]
        if filter != SessionFilter() { parameters["filter"] = filter.json().jsonText }
        if onlyNotices { parameters["kind"] = ActivityKind.notice.rawValue }
        return parameters
    }
}

/// What happened in all sessions, as far as it was loaded, newest first.
public struct Feed: Hashable, Sendable {
    /// More than anyone scrolls through, and still little for a phone's memory.
    public static let most = 3000

    public private(set) var entries: [Activity]
    /// The `before` of the page after the last one here; empty when there is none.
    public private(set) var more: String
    /// The log has nothing older. Nil when nothing was deleted from it yet.
    public private(set) var logStart: Instant?

    public init(entries: [Activity] = [], more: String = "", logStart: Instant? = nil) {
        self.entries = entries
        self.more = more
        self.logStart = logStart
        if entries.count > Self.most {
            self.entries = Array(entries.prefix(Self.most))
            self.more = self.entries.last?.cursor ?? ""
        }
    }

    /// It holds as much as it may, so nothing older is loaded.
    public var isFull: Bool { entries.count >= Self.most }

    /// The newest page, asked for again. What is older than its last entry stays when it is known how
    /// the two go together, and unless it is `cut`. What was there and is not in the page is gone: a
    /// late event writes the entries of its session anew.
    public func withNewest(_ page: ActivityPage, cut: Bool = false) -> Feed {
        let fresh = page.entries.distinct(by: \.cursor)
        let older = cut ? [] : entries.older(than: fresh, more: page.more)
        return Feed(entries: fresh + older, more: older.isEmpty ? page.more : more, logStart: page.logStart)
    }

    /// The page that `more` asked for.
    public func withOlder(_ page: ActivityPage) -> Feed {
        Feed(
            entries: (entries + page.entries).distinct(by: \.cursor), more: page.more,
            logStart: page.logStart ?? logStart)
    }

    public func rows(in zone: TimeZone, onlyNotices: Bool) -> [Row] {
        let turns = turns(of: entries)
        var rows: [Row] = []
        var headings = DayHeadings(zone: zone)
        for (entry, turn) in zip(entries, turns) {
            // A collector from before notices could be asked for alone gives everything.
            if turn.isOver || (onlyNotices && entry.kind != .notice) { continue }
            if let (day, key) = headings.heading(before: entry) { rows.append(.day(day, key: key)) }
            rows.append(.entry(entry, worked: turn.worked))
        }
        return rows
    }

    public enum Row: Hashable, Sendable, Identifiable {
        case day(LocalDate, key: String)
        /// With how many seconds the session had worked until this ended that. Nil when that is not known.
        case entry(Activity, worked: Int?)

        /// The same for as long as the row stands for the same thing, and no other row has it.
        public var id: String {
            switch self {
            case .day(_, let key): key
            case .entry(let entry, _): "e:" + entry.cursor
            }
        }
    }
}

/// The days of a list whose newest entry is first.
struct DayHeadings {
    let zone: TimeZone
    private var days: Set<LocalDate> = []
    private var day: LocalDate?

    init(zone: TimeZone) {
        self.zone = zone
    }

    /// The day of the entry with its key, when the one before it was on another day.
    mutating func heading(before entry: Activity) -> (LocalDate, String)? {
        guard let time = entry.time else { return nil }
        let its = LocalDate(time, in: zone)
        guard its != day else { return nil }
        day = its
        // Another zone's clock change cannot bring a day twice, but two entries out of order can.
        return (its, days.insert(its).inserted ? "d:\(its)" : "d:\(its) \(entry.cursor)")
    }
}

extension [Activity] {
    /// What is after the last entry of a page that was loaded again, when the two still meet.
    func older(than fresh: [Activity], more: String) -> [Activity] {
        guard !more.isEmpty, let last = fresh.last, let meets = lastIndex(where: { $0.cursor == last.cursor }) else {
            return []
        }
        return Array(self[(meets + 1)...])
    }
}

private struct Turn {
    /// A later entry says how this spell of work went on.
    var isOver = false
    /// Of the spell that this entry ended.
    var worked: Int?
}

/// For each entry how it belongs to its session's spells of work, as on the desktop. A filter can
/// leave entries out, so one ends a spell only when it says itself that the session was working.
private func turns(of entries: [Activity]) -> [Turn] {
    struct Spell {
        /// Its newest "working" entry.
        var last: Int
        var since: Instant
        /// Silence is no work.
        var stuckAt: Instant?
    }

    var turns = Array(repeating: Turn(), count: entries.count)
    var spells: [String: Spell] = [:]
    for (at, entry) in entries.enumerated().reversed() {
        let time = entry.time.orOldest
        if entry.kind == .stuck { spells[entry.sessionId]?.stuckAt = time }
        guard entry.changesState else { continue }

        var spell = entry.kind == .end || entry.from == .working ? spells[entry.sessionId] : nil
        if let last = spell?.last { turns[last].isOver = true }
        if let stuckAt = spell?.stuckAt {
            spell?.since.milliseconds += time.milliseconds - stuckAt.milliseconds
            spell?.stuckAt = nil
        }
        if entry.kind == .state && entry.state == .working {
            spell?.last = at
            spells[entry.sessionId] = spell ?? Spell(last: at, since: time)
        } else {
            turns[at].worked = spell?.since.seconds(to: time)
            spells[entry.sessionId] = nil
        }
    }
    return turns
}

extension Activity {
    /// What asks for me. Only this is in a badge, so that it stands out.
    public var isForMe: Bool { kind == .stuck || (kind == .state && (state == .needsInput || state == .error)) }
}

extension Notice {
    /// The same among the notifications, where each would be one.
    public static func isForMe(kind: String) -> Bool {
        switch kind {
        case "needs_input", "may_need_input", "stuck", "error", "ci_failed", "pr_blocked", "ready_to_merge": true
        default: false
        }
    }
}

extension [Feed.Row] {
    /// It has the same rows as `before`, and at most more after them.
    public func goesOn(from before: [Feed.Row]) -> Bool {
        count >= before.count && zip(self, before).allSatisfy { $0.id == $1.id }
    }

    /// Where to go on reading when the row at `first` of `before` is gone: its next one that is still
    /// here, or the end. Nil when the row itself is still here.
    public func place(of first: Int, from before: [Feed.Row]) -> Int? {
        guard before.indices.contains(first), !isEmpty else { return nil }
        let places = Dictionary(enumerated().map { ($1.id, $0) }, uniquingKeysWith: { $1 })
        guard places[before[first].id] == nil else { return nil }
        return before[(first + 1)...].lazy.compactMap { places[$0.id] }.first ?? count - 1
    }
}
