import Foundation

// How much of each account's plan is used (docs/protocol.md, "Account usage"), as the desktop has it
// in src/protocol/Usage.cpp and src/ui/data/UsageModel.cpp.

/// How much of one limit of a plan is used.
public struct UsageLimit: Hashable, Sendable {
    private static let mostMinutes = 366 * 24 * 60
    private static let mostText = 64

    /// How long it lasts, or 0 when only its name is known.
    public var minutes: Int
    /// The agent's own, for one of no known length.
    public var name: String
    /// The model that it is for, or empty for one that counts everything.
    public var scope: String
    /// In percent. Nil when it could not be read, which is not 0.
    public var used: Int?
    public var resetsAt: Instant?

    public init(minutes: Int = 0, name: String = "", scope: String = "", used: Int? = nil, resetsAt: Instant? = nil) {
        self.minutes = minutes
        self.name = name
        self.scope = scope
        self.used = used
        self.resetsAt = resetsAt
    }

    /// Nil for one that makes no sense here, which can be of a newer collector.
    init?(json: JSONObject) {
        func shortText(_ key: String) -> String? {
            guard let value = json[key] else { return "" }
            guard case .text(let text) = value, text.utf16.count <= Self.mostText else { return nil }
            return text
        }
        /// Nil is a wrong one, and nil inside it none.
        func number(_ key: String, _ range: ClosedRange<Int>) -> Int?? {
            if json[key] == nil { return .some(nil) }
            guard let number = json.integerOrNil(key), range.contains(number) else { return nil }
            return .some(number)
        }
        guard let name = shortText("name"), let scope = shortText("scope"),
            let minutes = number("minutes", 1...Self.mostMinutes), let used = number("used", 0...100)
        else { return nil }
        let resetsAt = json.time("resets_at")
        if minutes == nil && name.isEmpty || json["resets_at"] != nil && resetsAt == nil { return nil }
        self.init(
            minutes: minutes ?? 0, name: minutes == nil ? name : "", scope: scope, used: used, resetsAt: resetsAt)
    }

    var json: JSONObject {
        var json: JSONObject = [:]
        json.say("minutes", minutes)
        json.say("name", name)
        json.say("scope", scope)
        json["used"] = used.map(JSON.integer)  // 0 says something here
        json.say("resets_at", resetsAt)
        return json
    }

    public func hasStartedAgain(at now: Instant) -> Bool { resetsAt.map { $0 <= now } ?? false }

    /// What was used before it started again is never shown.
    public func used(at now: Instant) -> Int? { hasStartedAgain(at: now) ? nil : used }
}

/// Why there are no limits.
public enum UsageTrouble: String, Sendable {
    /// Such as with an API key.
    case noPlan = "no_plan"
    /// An answer in another form than is known.
    case unreadable
    case noAnswer = "no_answer"
}

/// What an agent said once of one account's plan.
public struct UsageReading: Hashable, Sendable {
    private static let mostLimits = 20
    private static let old = 30 * 60 * 1000

    public var agent: String
    public var accountId: String
    /// Where it is signed in: "~/.claude-work".
    public var accountPlace: String
    /// The one that read it.
    public var machine: String
    public var takenAt: Instant?
    public var limits: [UsageLimit]
    /// Nil while there are limits.
    public var trouble: UsageTrouble?

    public init(json: JSONObject) {
        agent = json.text("agent")
        accountId = json.text("account_id")
        accountPlace = json.text("account_place")
        machine = json.text("machine")
        takenAt = json.time("taken_at")
        let hasTrouble = !json.text("trouble").isEmpty
        limits =
            hasTrouble ? [] : Array(json.objects("limits").compactMap(UsageLimit.init(json:)).prefix(Self.mostLimits))
        trouble = limits.isEmpty ? json.named("trouble") ?? .noAnswer : nil
    }

    /// The answer of `GET /usage`, and what the stream's `usage` has.
    public static func list(from answer: JSONObject) -> [UsageReading] {
        answer.objects("usage").map(UsageReading.init(json:))
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("agent", agent)
        json.say("account_id", accountId)
        json.say("account_place", accountPlace)
        json.say("machine", machine)
        json.say("taken_at", takenAt)
        json.say("limits", limits.map(\.json))
        json.say("trouble", trouble?.rawValue ?? "")
        return json
    }

    /// Too long ago to rely on.
    public func isOld(at now: Instant) -> Bool {
        takenAt.map { now.milliseconds - $0.milliseconds > Self.old } ?? true
    }
}

public enum UsageOrder: String, CaseIterable, Sendable {
    case fullest, name
}

/// The settings of a view of the account usage: those of the desktop's panel.
public struct UsageSettings: ViewSettings {
    /// Only its account and its agent count: a limit is of no session.
    public var filter = SessionFilter()
    public var order = UsageOrder.fullest
    /// Whether the limits of single models show.
    public var modelLimits = true
    /// As it was read. What only a newer version knows of it is written back.
    public private(set) var stored: JSONObject = [:]

    public init() {}

    public init(json: JSONObject) {
        let filter = SessionFilter(json: json.object("filter"))
        self.filter.account = filter.account
        self.filter.agent = filter.agent
        order = json.named("order") ?? order
        modelLimits = json.flagOrNil("model_limits") ?? modelLimits
        stored = json
    }

    public var json: JSONObject {
        var json = stored
        json["filter"] = filter.json(over: stored.object("filter")).nonEmpty
        json["order"] = order == .fullest ? nil : .text(order.rawValue)
        json["model_limits"] = modelLimits ? nil : .bool(false)
        return json
    }
}

/// An account with its limits, as a view shows it.
public struct AccountUsage: Hashable, Sendable, Identifiable {
    public var id: String
    /// The account's name, or where it is.
    public var title: String
    public var agent: String
    /// How many it has that neither ended nor are archived.
    public var sessions: Int
    public var takenAt: Instant?
    public var isOld: Bool
    public var limits: [UsageLimit]
    /// Why there are no limits.
    public var trouble: UsageTrouble?

    /// The accounts of all readings, in the order of the view.
    public static func list(
        _ readings: [UsageReading], sessions: [Session], settings: UsageSettings, now: Instant
    ) -> [AccountUsage] {
        let accounts = Dictionary(grouping: sessions) { Self.id($0.agent, $0.accountId) }
        let shown = readings.compactMap { reading -> AccountUsage? in
            let id = Self.id(reading.agent, reading.accountId)
            let own = accounts[id] ?? []
            let name = own.last { !$0.account.isEmpty }?.account ?? ""
            guard settings.filter.agent.matches(reading.agent), settings.filter.account.matches(name) else {
                return nil
            }
            // An agent can have no others, and its account would then say nothing.
            let hasWhole = reading.limits.contains { $0.scope.isEmpty }
            let place = [reading.accountPlace, reading.machine].filter { !$0.isEmpty }.joined(separator: " · ")
            return AccountUsage(
                id: id, title: name.isEmpty ? place : name, agent: reading.agent,
                sessions: own.count { $0.state != .ended && !$0.isArchived }, takenAt: reading.takenAt,
                isOld: reading.isOld(at: now),
                limits: reading.limits.filter { settings.modelLimits || !hasWhole || $0.scope.isEmpty },
                trouble: reading.trouble)
        }
        let places = shown.map { account in
            // Only what is known counts.
            let fullest = account.limits.compactMap { $0.used(at: now) }.max() ?? -1
            return (
                settings.order == .fullest ? -fullest : 0, Letters(ignoringCase: account.title), Letters(account.id)
            )
        }
        return shown.indices.sorted { places[$0] < places[$1] }.map { shown[$0] }
    }

    private static func id(_ agent: String, _ account: String) -> String { "\(agent) \(account)" }
}

extension Texts {
    /// "24% used, starts again on Sat 15:00"
    public static func usage(_ limit: UsageLimit, now: Instant, in zone: TimeZone) -> String {
        [limit.used(at: now).map { "\($0)% used" } ?? "", usageDetail(limit, now: now, in: zone)]
            .filter { !$0.isEmpty }.joined(separator: ", ")
    }

    /// Of that, what a line has beside the number and the bar.
    public static func usageDetail(_ limit: UsageLimit, now: Instant, in zone: TimeZone) -> String {
        let isToday = limit.resetsAt.map { LocalDate($0, in: zone) } == LocalDate(now, in: zone)
        if limit.hasStartedAgain(at: now) {
            return
                "started again \(isToday ? "at" : "on") \(moment(limit.resetsAt, now: now, in: zone)), not read since"
        }
        if limit.used == nil { return "unknown" }
        guard let time = limit.resetsAt else { return "" }
        return isToday
            ? "starts again at \(clock(time, in: zone)), in \(duration(seconds: now.seconds(to: time)))"
            : "starts again on \(momentAhead(time, now: now, in: zone))"
    }

    /// "5 hours", "Week · Fable"
    public static func usageLimit(_ limit: UsageLimit) -> String {
        let (hour, day, week) = (60, 24 * 60, 7 * 24 * 60)
        func several(_ length: Int, _ one: String, _ many: String) -> String {
            limit.minutes == length ? one : "\(limit.minutes / length) \(many)"
        }
        let name =
            switch limit.minutes {
            case ...0: limit.name
            case let minutes where minutes % week == 0: several(week, "Week", "weeks")
            case let minutes where minutes % day == 0: several(day, "Day", "days")
            case let minutes where minutes % hour == 0: several(hour, "Hour", "hours")
            default: "\(limit.minutes) min"
            }
        return limit.scope.isEmpty ? name : "\(name) · \(limit.scope)"
    }

    /// "read just now", "read 4 min ago". Empty when it is not known.
    public static func readAgo(_ then: Instant?, now: Instant) -> String {
        guard let then else { return "" }
        return then.seconds(to: now) < 60 ? "read just now" : "read \(age(then, now: now)) ago"
    }

    public static func usageTrouble(_ trouble: UsageTrouble, agent: String) -> String {
        switch trouble {
        case .noPlan: "No plan with limits"
        case .unreadable: "\(self.agent(agent))'s answer cannot be read"
        case .noAnswer: "No answer"
        }
    }
}
