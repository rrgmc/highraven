import Foundation

private let maxText = 160
private let maxCount = 1_000_000
/// The longest time that a report may give, 7 days: more is no rough figure of a session's work.
private let maxSeconds = 7 * 24 * 60 * 60
/// How long a report that is out of date still shows.
private let outdatedReportShows = 60 * 60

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
    /// Until all of it is done, from when it said so: 0 for not known.
    public var etaSeconds = 0
    /// How often it reports: 0 when it does so only when it is asked.
    public var everySeconds = 0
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
        etaSeconds = Self.seconds(json.int("eta_seconds"))
        everySeconds = Self.seconds(json.int("every_seconds"))
        goal = cleanLine(json.text("goal"), maxLength: maxText)
        now = cleanLine(json.text("now"), maxLength: maxText)
        next = cleanLine(json.text("next"), maxLength: maxText)
        steps = SessionTask.list(from: json.objects("steps"))
        // An interval alone says nothing of the work.
        var said = self
        said.everySeconds = 0
        if said == SessionProgress() { return nil }
    }

    /// 0 for one that cannot be.
    private static func seconds(_ value: Int) -> Int { (1...maxSeconds).contains(value) ? value : 0 }

    public var json: JSONObject {
        var json: JSONObject = [:]
        if let percent { json["percent"] = .integer(percent) }
        json.say("guess", isGuess)
        if total > 0 {
            json["done"] = .integer(done)
            json["total"] = .integer(total)
        }
        if etaSeconds > 0 { json["eta_seconds"] = .integer(etaSeconds) }
        if everySeconds > 0 { json["every_seconds"] = .integer(everySeconds) }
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
    /// Of a report: `Session.reportedLeft(now:)`.
    public var secondsLeft: Int?
}

extension Session {
    /// It stopped before its list was done. What it reported since says more, on a line of its own.
    public func hasUnfinishedTasks(now: Instant) -> Bool {
        state != .working && state != .ended && tasks.completed < tasks.count
            && (progressAt.orOldest < tasksAt.orOldest || currentReport(now: now) == nil)
    }

    /// I asked it something after it reported its progress. A prompt of its own goes on with the same work.
    public var wasAskedSinceReport: Bool {
        progress != nil && progressAt.orOldest < myPromptAt.orOldest
    }

    /// And no newer report is about to come: one that reports at an interval may leave out one.
    public func isProgressOutdated(now: Instant) -> Bool {
        wasAskedSinceReport && now >= progressAt.orOldest.adding(seconds: 2 * (progress?.everySeconds ?? 0))
    }

    /// What it reported, unless that has been out of date for a while.
    public func reportToShow(now: Instant) -> SessionProgress? {
        isProgressOutdated(now: now.adding(seconds: -outdatedReportShows)) ? nil : progress
    }

    /// One that was all done says nothing of what I asked since.
    private func currentReport(now: Instant) -> SessionProgress? {
        wasAskedSinceReport && progress?.percent == 100 ? nil : reportToShow(now: now)
    }

    /// How many seconds it may still need, by what it reported (docs/protocol.md, "Progress"). Nil when it did
    /// not say, when that time is over, or when the report says nothing of now.
    public func reportedLeft(now: Instant) -> Int? {
        guard let progress, progress.etaSeconds > 0, progress.percent != 100, let progressAt, state != .ended,
            !isProgressOutdated(now: now)
        else { return nil }
        // While nothing goes on, the work that is left stays as much as it was.
        let isStopped = [.finished, .idle, .needsInput, .error].contains(state)
        let until = isStopped ? min(stateSince ?? now, now) : now
        let left = progress.etaSeconds - max(0, progressAt.seconds(to: until))
        return left > 0 ? left : nil
    }

    /// Nil when neither its list of tasks nor a report says anything of now.
    public func shownProgress(now: Instant) -> ShownProgress? {
        let report = currentReport(now: now)
        let isListNewer = !tasksMayBeOutOfDate && (progressAt.orOldest < tasksAt.orOldest || wasAskedSinceReport)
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
                step: $0.current, isOld: isProgressOutdated(now: now), since: progressAt,
                secondsLeft: reportedLeft(now: now))
        }
    }
}
