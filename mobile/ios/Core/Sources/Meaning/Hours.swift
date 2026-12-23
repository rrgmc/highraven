import Foundation

/// Which sessions an hour lists.
public enum HoursList: String, Sendable {
    /// Those whose counted time in it is at least `HoursCount.least`.
    case worked
    /// Those too whose summary changed in it.
    case summaryOrWorked = "summary"
}

/// What a view of the hours counts as time (docs/protocol.md, "What an hour counts").
public struct HoursCount: Hashable, Sendable {
    /// The time that a session waited for my answer counts too.
    public var waiting = false
    /// The time while only subagents or its own tasks run is working.
    public var background = true
    /// That a wait counts for. Zero for no limit.
    public var longestWait = Duration.seconds(1800)
    /// Of counted time in an hour, to be listed.
    public var least = Duration.seconds(60)
    public var list = HoursList.worked

    public init() {}

    public init(json: JSONObject) {
        /// Nil when it is no number. One that is no time is none at all, as on the desktop.
        func duration(_ key: String) -> Duration? {
            switch json[key] {
            case .integer, .number: .seconds(max(0, json.integer(key)))
            default: nil
            }
        }
        waiting = json.flagOrNil("waiting") ?? waiting
        background = json.flagOrNil("background") ?? background
        longestWait = duration("longest_wait_seconds") ?? longestWait
        least = duration("least_seconds") ?? least
        list = json.named("list") ?? list
    }

    public var json: JSONObject {
        [
            "waiting": .bool(waiting), "background": .bool(background),
            "longest_wait_seconds": .integer(longestWait.wholeSeconds), "least_seconds": .integer(least.wholeSeconds),
            "list": .text(list.rawValue),
        ]
    }
}

/// The settings of a view of the hours, in the format of the desktop's panel.
public struct HoursSettings: Hashable, Sendable {
    public var filter = SessionFilter()
    public var count = HoursCount()
    /// What a line says beside the project. Only the machine counts here.
    public var columns: [GroupLevel] = []
    /// As it was read. What only a newer version knows of it is written back.
    public private(set) var stored: JSONObject = [:]

    public init() {}

    public init(json: JSONObject) {
        filter = SessionFilter(json: json.object("filter"))
        count = HoursCount(json: json.object("count"))
        columns = GroupLevel.levels(json.texts("columns"))
        stored = json
    }

    public var showsMachine: Bool {
        get { columns.contains(.machine) }
        set { columns = columns.filter { $0 != .machine } + (newValue ? [.machine] : []) }
    }

    public var json: JSONObject {
        let before = HoursSettings(json: stored)
        var json = stored
        json["filter"] = filter.json(over: stored.object("filter")).nonEmpty
        // What was not changed stays as a newer version wrote it, with the names that are not known here.
        if columns != before.columns { json["columns"] = .texts(columns.map(\.rawValue)) }
        if json["columns"] == .list([]) { json["columns"] = nil }
        let counted = stored.object("count")
        var written = counted.merging(count.json) { $1 }
        if count.list == before.count.list, let list = counted["list"] { written["list"] = list }
        json["count"] = .object(written)
        return json
    }
}

/// What is asked of `GET /hours`. Two that are equal have the same answer at the same time.
public struct HoursRequest: Hashable, Sendable {
    /// Nil for today, which goes on to the next day at midnight.
    public var day: LocalDate?
    public var filter: SessionFilter
    public var count: HoursCount

    public init(day: LocalDate? = nil, filter: SessionFilter = SessionFilter(), count: HoursCount = HoursCount()) {
        self.day = day
        self.filter = filter
        self.count = count
    }

    public var query: [String: String] {
        var query = ["count": count.json.jsonText]
        query["day"] = day?.description
        if filter != SessionFilter() { query["filter"] = filter.json().jsonText }
        return query
    }
}

/// An hour's heading, and a line for each session that it lists.
public struct Hour: Hashable, Sendable {
    /// Nil for a time that makes no sense.
    public var start: Instant?
    public var end: Instant?
    public var isCurrent = false
    /// At its end, or now, of every session that the filter lets in, listed or not.
    public var needsInput = 0
    public var stuck = 0
    /// During it.
    public var ended = 0
    /// In seconds, of those it lists. Sessions that work at once add up, so it can pass the hour.
    public var counted = 0
    public var sessions: [HourSession] = []

    public init(start: Instant? = nil, end: Instant? = nil) {
        self.start = start
        self.end = end
    }

    /// As the desktop does: those whose summary changed in their order, then the others.
    public init(json: JSONObject) {
        start = json.time("start")
        end = json.time("end")
        isCurrent = json.flag("current")
        needsInput = json.int("needs_input")
        stuck = json.int("stuck")
        ended = json.int("ended")
        counted = json.integerOrNil("counted_seconds") ?? json.integer("worked_seconds")

        var places: [String: Int] = [:]
        func change(_ json: JSONObject, _ how: (inout HourSession) -> Void) {
            let new = HourSession(heading: json)
            let at = places[new.id] ?? sessions.count
            if at == sessions.count {
                sessions.append(new)
                places[new.id] = at
            }
            how(&sessions[at])
        }
        for line in json.objects("lines") {
            change(line) {
                $0 = HourSession(heading: line)
                $0.summary = line.text("summary")
                $0.state = line.named("state") ?? .unknown
                $0.isStuck = line.flag("stuck")
            }
        }
        for one in json.objects("sessions") {
            change(one) {
                $0.times = WorkTimes(json: one)
                // An older collector counts working time alone, and does not say so.
                $0.counted = one.integerOrNil("counted_seconds") ?? $0.times.worked
            }
        }
    }

    /// "14:00–15:00" in the zone, this device's. When that is another one than the collector's, an hour
    /// of its `day` can begin on another day here, which it then says: "30 Nov 23:00–00:00".
    public func span(of day: LocalDate?, in zone: TimeZone, to: String = "–") -> String {
        let times = Texts.clock(start, in: zone) + to + Texts.clock(end, in: zone)
        guard let day, let here = start.map({ LocalDate($0, in: zone) }), here != day else { return times }
        return "\(Texts.shortDay(here)) \(times)"
    }
}

/// A session in an hour.
public struct HourSession: Hashable, Sendable, Identifiable {
    public var id: String
    public var title: String
    public var project: String
    public var machine: String
    /// The newest of the hour. Empty when it did not change in it.
    public var summary = ""
    /// At the end of the hour, or now. Only known when its summary changed.
    public var state: SessionState?
    public var isStuck = false
    /// In seconds, what the settings count of `times`.
    public var counted = 0
    /// All of them, whatever counts.
    public var times = WorkTimes()

    public init(id: String, title: String = "", project: String = "", machine: String = "") {
        self.id = id
        self.title = title
        self.project = project
        self.machine = machine
    }

    fileprivate init(heading json: JSONObject) {
        self.init(
            id: json.text("session"), title: json.text("title"), project: json.text("project"),
            machine: json.text("machine"))
    }
}

/// The answer of `GET /hours`. Its days and hours are those of the collector's clock and time zone.
public struct HoursDay: Hashable, Sendable {
    /// Nil when it did not say.
    public var day: LocalDate?
    public var today: LocalDate?
    /// The oldest one that it still knows something of.
    public var firstDay: LocalDate?
    /// The newest first, without those in which nothing happened.
    public var hours: [Hour] = []

    public init() {}

    public init(json: JSONObject) {
        day = LocalDate(text: json.text("day"))
        today = LocalDate(text: json.text("today"))
        firstDay = LocalDate(text: json.text("first_day"))
        hours = json.objects("hours").map(Hour.init(json:))
    }

    /// In seconds.
    public var counted: Int { hours.reduce(0) { $0 &+ $1.counted } }
}
