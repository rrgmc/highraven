import Foundation

private let maxText = 160
private let maxCount = 1_000_000

/// How far a session says that it is, when it is asked (docs/protocol.md, "Progress"). It sends what it has
/// at hand, so any of it can be missing.
public struct SessionProgress: Hashable, Sendable {
    /// 0 to 100.
    public var percent: Int?
    /// The percentage is the agent's; else it was counted.
    public var isGuess = false
    /// "13/20", when it has such a count: `total` is 0 for none.
    public var done = 0
    public var total = 0
    public var goal = ""
    /// What it works on.
    public var now = ""
    public var next = ""
    public var steps: [SessionTask] = []

    public init() {}

    /// Nil when it says nothing at all.
    public init?(json: JSONObject) {
        percent = json.integerOrNil("percent").map { min(max($0, 0), 100) }
        isGuess = percent != nil && json.flag("guess")
        total = min(max(json.int("total"), 0), maxCount)
        done = min(max(json.int("done"), 0), total)
        goal = cleanLine(json.text("goal"), maxLength: maxText)
        now = cleanLine(json.text("now"), maxLength: maxText)
        next = cleanLine(json.text("next"), maxLength: maxText)
        steps = SessionTask.list(from: json.objects("steps"))
        if self == SessionProgress() { return nil }
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        if let percent { json["percent"] = .integer(percent) }
        json.say("guess", isGuess)
        if total > 0 {
            json["done"] = .integer(done)
            json["total"] = .integer(total)
        }
        json.say("goal", goal)
        json.say("now", now)
        json.say("next", next)
        json.say("steps", steps.map(\.json))
        return json
    }

    /// What it works on: `now`, or else the step in progress, the next one, or the goal.
    public var current: String {
        [now, steps.current?.text ?? "", next].first { !$0.isEmpty } ?? goal
    }
}

/// What a session's line of progress shows: its agent's own list of tasks while it works, or what it
/// reported, whichever says more now.
public struct ShownProgress: Hashable, Sendable {
    public var isReport: Bool
    public var percent: Int?
    public var isGuess: Bool
    public var done: Int
    public var total: Int
    public var step: String
    /// The list may be out of date, or I asked something else since the report.
    public var isOld: Bool
    /// When the step of the list began, or the report was made.
    public var since: Instant?
}

extension Session {
    /// It stopped before its list was done. What it reported since says more, on a line of its own.
    public var hasUnfinishedTasks: Bool {
        state != .working && state != .ended && tasks.completed < tasks.count
            && (progressAt.orOldest < tasksAt.orOldest || shownProgress == nil)
    }

    /// The same as `isSummaryOutdated`, for what it reported of its progress.
    public var isProgressOutdated: Bool { progress != nil && progressAt.orOldest < lastPromptAt.orOldest }

    /// Nil when neither its list of tasks nor a report says anything of now.
    public var shownProgress: ShownProgress? {
        // One that was all done says nothing of what I asked since.
        let report = progress.flatMap { isProgressOutdated && $0.percent == 100 ? nil : $0 }
        let isListNewer = !tasksMayBeOutOfDate && (progressAt.orOldest < tasksAt.orOldest || isProgressOutdated)
        // In another state the list says where it stopped, not what goes on.
        if state == .working, let step = tasks.current, report == nil || isListNewer {
            let done = tasks.completed
            return ShownProgress(
                isReport: false, percent: done * 100 / tasks.count, isGuess: false, done: done, total: tasks.count,
                step: step.text, isOld: tasksMayBeOutOfDate, since: step.startedAt)
        }
        return report.map {
            ShownProgress(
                isReport: true, percent: $0.percent, isGuess: $0.isGuess, done: $0.done, total: $0.total,
                step: $0.current, isOld: isProgressOutdated, since: progressAt)
        }
    }
}
