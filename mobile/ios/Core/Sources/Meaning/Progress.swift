import Foundation

private let maxText = 160
private let maxCount = 1_000_000
/// The longest time that a report may give, 7 days: more is no rough figure of a session's work.
private let maxSeconds = 7 * 24 * 60 * 60
/// How long a report shows at most once I asked something else, counted from the report: so many of its
/// intervals, or this time for one that names none.
private let intervalsShown = 3
private let outdatedReportShows = 60 * 60
/// How long a session that only has a task of its own counts as active after its last event.
private let activeWithin = 10 * 60
/// After longer than this without a poll nobody knows whether checks still go on.
private let checksKnownFor = 20 * 60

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
    /// What the session waits for with nobody knowing how long, such as "!123 merges". The time left is then only
    /// of the work that follows, and stands still. Never without such a time.
    public var after = ""
    /// How often it reports: 0 when it does so only when it is asked.
    public var everySeconds = 0
    /// When that ends by itself.
    public var until: Instant?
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
        after = etaSeconds > 0 ? cleanLine(json.text("after"), maxLength: maxText) : ""
        everySeconds = Self.seconds(json.int("every_seconds"))
        until = everySeconds > 0 ? json.time("until") : nil
        goal = cleanLine(json.text("goal"), maxLength: maxText)
        now = cleanLine(json.text("now"), maxLength: maxText)
        next = cleanLine(json.text("next"), maxLength: maxText)
        steps = SessionTask.list(from: json.objects("steps"))
        // An interval alone says nothing of the work.
        var said = self
        said.everySeconds = 0
        said.until = nil
        if said == SessionProgress() { return nil }
    }

    /// 0 for one that cannot be.
    static func seconds(_ value: Int) -> Int { (1...maxSeconds).contains(value) ? value : 0 }

    public var json: JSONObject {
        var json: JSONObject = [:]
        if let percent { json["percent"] = .integer(percent) }
        json.say("guess", isGuess)
        if total > 0 {
            json["done"] = .integer(done)
            json["total"] = .integer(total)
        }
        if etaSeconds > 0 { json["eta_seconds"] = .integer(etaSeconds) }
        json.say("after", after)
        if everySeconds > 0 { json["every_seconds"] = .integer(everySeconds) }
        json.say("until", until)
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

    /// Its percentage, or else that of its count.
    var share: Int? { percent ?? (total > 0 ? done * 100 / total : nil) }
}

/// What a session's line of progress shows: its agent's own list of tasks while it works, what it reported, or
/// both together (docs/protocol.md, "Progress"). With neither, the jobs of its checks that go on: each is a step,
/// or each stage of many.
public struct ShownProgress: Hashable, Sendable {
    public enum Source: String, Sendable { case tasks, report, both, checks }

    /// The most steps that a bar draws one by one.
    public static let mostDrawnSteps = 12

    public var source: Source
    public var percent: Int?
    public var isGuess = false
    public var done = 0
    public var total = 0
    public var step = ""
    /// Else it is the one in progress in the list.
    public var isStepReported = false
    /// The list may be out of date, or I asked something else since the report. With both it is only the list,
    /// as a report that is out of date gives way to it.
    public var isOld = false
    /// When the step of the list began, or the report was made.
    public var since: Instant?
    /// `Session.reportedLeft(now:)`, or else the most of `Session.listLeft(now:)`, or `Session.checksLeft(now:)`.
    /// From 0 down it is overdue, by so much; 0 when nobody knows by how much.
    public var secondsLeft: Int?
    /// The least of `Session.listLeft(now:)`: "~20–60 min".
    public var secondsLeftFrom: Int?
    /// Of the checks: more work may follow them.
    public var isLeftAtLeast = false
    /// `SessionProgress.after`, when the time left is of the report.
    public var leftAfter = ""
    /// One for each step of the list, when they are few enough.
    public var steps: [TaskStatus] = []
    /// Of checks: how much of each step is done, in percent.
    public var shares: [Int] = []
    /// Where it stopped before its list was done. Its bar is gray, but the time of its checks is not old.
    public var isStopped = false

    public var hasReport: Bool { source == .report || source == .both }
    public var hasTasks: Bool { source == .tasks || source == .both }
    public var isOfChecks: Bool { source == .checks }
    /// A count, a percentage or the time left.
    public var hasNumbers: Bool { percent != nil || total > 0 || secondsLeft != nil }
    /// The report's percentage and time left are as old as the report, also beside an old list.
    public var isShareOld: Bool { isOld && source != .both }
    public var isLeftOld: Bool { isShareOld && !isStopped }
    /// The time that it should have taken is over, and it still goes on.
    public var isOverdue: Bool { secondsLeft.map { $0 <= 0 } ?? false }
    /// Its own figure says more than its steps do, so it has a bar over theirs. One that was counted does not,
    /// unless the steps may be out of date.
    public var hasOwnShare: Bool { !steps.isEmpty && percent != nil && (isGuess || (isOld && source == .both)) }

    /// Whether its count is that of this list, so that a badge with "2/4" would only say it again.
    public func hasCount(of tasks: [SessionTask]) -> Bool {
        total > 0 && total == tasks.count && done == tasks.completed
    }
}

extension ShownProgress {
    /// Only the time left, for where a list or a report says the rest.
    public init(secondsLeft: Int?, isLeftAtLeast: Bool = false, after: String = "") {
        self.init(
            source: .report, percent: nil, secondsLeft: secondsLeft, isLeftAtLeast: isLeftAtLeast,
            leftAfter: secondsLeft == nil ? "" : after)
    }
}

/// Reports that come at an interval: when the next one does, unless the last one was sent, and when they end by
/// themselves, when they do.
public struct ReportSchedule: Hashable, Sendable {
    public var due: Instant?
    public var ends: Instant?

    /// By a report of `at`. Nil when none is to come any more: the time is over, or one was left out.
    init?(after at: Instant?, every seconds: Int, until: Instant?, now: Instant) {
        guard seconds > 0, let at, now < at.adding(seconds: 2 * seconds) else { return nil }
        if let until, now >= until { return nil }
        let next = at.adding(seconds: seconds)
        ends = until
        due = until.map { next <= $0 } ?? true ? next : nil
    }
}

extension Session {
    /// It stopped before its list was done. What it reported since says more, on a line of its own.
    public func hasUnfinishedTasks(now: Instant) -> Bool {
        state != .working && state != .ended && tasks.completed < tasks.count
            && (progressAt.orOldest < tasksAt.orOldest || reportToShow(now: now) == nil)
    }

    /// I asked it something after it reported its progress. A prompt of its own goes on with the same work.
    public var wasAskedSinceReport: Bool {
        progress != nil && progressAt.orOldest < myPromptAt.orOldest
    }

    /// It counted other things than the steps of its list, or its list as it stood at another time.
    public var reportsAnotherCount: Bool {
        guard let progress, progress.total > 0, !tasks.isEmpty else { return false }
        return progress.total != tasks.count || progress.done != tasks.completed
    }

    /// The age of its report counts from here. It paused its reports while it waited for me, and did no work
    /// meanwhile, so the last one is as good as new when they go on.
    var progressCountsFrom: Instant? { [progressAt, progressResumedAt].compactMap(\.self).max() }

    /// And no newer report is about to come: one that reports at an interval may leave out one.
    public func isProgressOutdated(now: Instant) -> Bool {
        wasAskedSinceReport && now >= progressCountsFrom.orOldest.adding(seconds: 2 * (progress?.everySeconds ?? 0))
    }

    /// What it reported. Once I asked something else, one of 100% is dropped at once, as it says nothing of
    /// that, and any other after a while (docs/protocol.md, "Progress").
    public func reportToShow(now: Instant) -> SessionProgress? {
        guard let progress, wasAskedSinceReport else { return progress }
        let shows = progress.everySeconds > 0 ? intervalsShown * progress.everySeconds : outdatedReportShows
        return progress.percent == 100 || now >= progressCountsFrom.orOldest.adding(seconds: shows) ? nil : progress
    }

    /// How many seconds it may still need, by what it reported (docs/protocol.md, "Progress"). Below 0 for
    /// how long that time is over while it still works. Nil when it did not say, or when the report says nothing
    /// of now.
    public func reportedLeft(now: Instant) -> Int? {
        guard let progress, progress.etaSeconds > 0, progress.percent != 100, let from = progressCountsFrom,
            state != .ended, !isProgressOutdated(now: now)
        else { return nil }
        // The work has not begun, and nobody knows when it will.
        if !progress.after.isEmpty { return progress.etaSeconds }
        // While nothing goes on, the work that is left stays as much as it was.
        let isStopped = [.finished, .idle, .needsInput, .error].contains(state)
        let until = isStopped ? min(stateSince ?? now, now) : now
        let left = progress.etaSeconds - max(0, from.seconds(to: until))
        if left > 0 { return left }
        // Overdue is only what goes on, and is not all done by its count either.
        return isStopped || progress.share == 100 ? nil : left
    }

    /// When its next progress report or summary comes, when they do at an interval.
    public func progressSchedule(now: Instant) -> ReportSchedule? {
        guard let progress, state != .ended else { return nil }
        return ReportSchedule(
            after: progressCountsFrom, every: progress.everySeconds, until: progress.until, now: now)
    }
    public func summarySchedule(now: Instant) -> ReportSchedule? {
        if summary.isEmpty || state == .ended { return nil }
        return ReportSchedule(
            after: [summaryAt, summaryResumedAt].compactMap(\.self).max(), every: summaryEverySeconds,
            until: summaryUntil, now: now)
    }

    /// Something happens in it now: a turn, a subagent, or a task of its own that is not silent
    /// (docs/protocol.md, "Active now").
    public func isActiveNow(_ now: Instant) -> Bool {
        if isStuck || isStale { return false }
        if state == .working { return true }
        guard state == .background else { return false }
        if subagents > 0 { return true }
        // A wait on CI alone is the forge's work.
        guard background else { return false }
        if now <= lastEventAt.orOldest.adding(seconds: activeWithin) { return true }
        // It said not long ago how far it is, and that the rest waits for nothing.
        guard let progress, progress.percent != 100, progress.after.isEmpty, !isProgressOutdated(now: now) else {
            return false
        }
        return progressSchedule(now: now) != nil || (reportedLeft(now: now) ?? 0) > 0
    }

    /// How many seconds its checks that go on, `goingChecks(now:)`, still run, the longest of them. 0 when they
    /// are overdue.
    public func checksLeft(now: Instant) -> Int? {
        goingChecks(now: now).compactMap { $0.checks.secondsLeft(polledAt: $0.polledAt, now: now) }.max()
    }

    /// The checks that go on of its open pull requests, of its tags and of a branch without a pull request, with
    /// when they were polled. Not those of the default branch, which are not its own. Those of one commit count once.
    private func goingChecks(now: Instant) -> [(checks: Checks, polledAt: Instant?)] {
        var going: [(checks: Checks, polledAt: Instant?)] = []
        var commits: Set<String> = []
        func add(_ checks: Checks?, _ sha: String, _ polledAt: Instant?) {
            guard let checks, checks.isRunning, (polledAt?.seconds(to: now) ?? 0) < checksKnownFor,
                sha.isEmpty || commits.insert(sha).inserted
            else { return }
            going.append((checks, polledAt))
        }
        for repo in forge {
            for pull in repo.pulls where pull.isOpen { add(pull.checks, pull.headSha, pull.polledAt) }
            for tag in repo.tags { add(tag.checks, tag.sha, tag.polledAt) }
            if let commit = repo.commit, !commit.isOnDefaultBranch { add(commit.checks, commit.sha, commit.polledAt) }
        }
        return going
    }

    /// How far those checks are. Nil for one that stopped before its list was done, as that says more.
    private func checksProgress(now: Instant) -> ShownProgress? {
        let going = goingChecks(now: now)
        // One at work gets here with no step of its list going on.
        guard state != .ended, state == .working || tasks.completed == tasks.count, !going.isEmpty else { return nil }
        let done = going.map { $0.checks.passed + $0.checks.failed }.reduce(0, +)
        let total = going.map(\.checks.counted).reduce(0, +)
        let left = checksLeft(now: now)
        var shown = ShownProgress(source: .checks, percent: done * 100 / total, done: done, total: total)
        // Other jobs may follow those that run.
        (shown.secondsLeft, shown.isLeftAtLeast) = (left, left != nil)
        let pieces = going.flatMap(\.checks.pieces)
        guard going.allSatisfy({ !$0.checks.pieces.isEmpty }), pieces.count <= ShownProgress.mostDrawnSteps else {
            return shown
        }
        // Those of several commits in one order: done, running, queued.
        let states: [(state: String, status: TaskStatus)] = [
            ("passed", .completed), ("failed", .failed), ("running", .inProgress),
        ]
        for (state, status) in states {
            for job in pieces where job.state == state {
                shown.steps.append(status)
                shown.shares.append(job.share(now: now))
            }
        }
        let waiting = pieces.count - shown.steps.count
        shown.steps += Array(repeating: .pending, count: waiting)
        shown.shares += Array(repeating: 0, count: waiting)
        return shown
    }

    /// Nil when neither its list of tasks nor a report says anything of now, and no checks go on.
    public func shownProgress(now: Instant) -> ShownProgress? {
        guard var shown = listOrReport(now: now) else { return checksProgress(now: now) }
        if shown.secondsLeft != nil { shown.leftAfter = progress?.after ?? "" }
        if (shown.secondsLeft ?? 0) <= 0, !shown.isShareOld, shown.percent != 100, state != .ended {
            addLeft(to: &shown, now: now)
        }
        return shown
    }

    /// The time of its own list or of its checks, when there is none yet or one that is over.
    private func addLeft(to shown: inout ShownProgress, now: Instant) {
        // That its own time is over says more than a guess by other lists.
        let list = shown.secondsLeft == nil ? listLeft(now: now) : nil
        // Work goes on after the checks as a rule, so theirs is the least that it takes.
        let checks = checksLeft(now: now)
        if let list, (checks ?? 0) <= list.most {
            (shown.secondsLeft, shown.secondsLeftFrom) = (list.most, max(list.least, checks ?? 0))
        } else if let checks, shown.secondsLeft == nil || checks > 0 {
            (shown.secondsLeft, shown.isLeftAtLeast) = (checks, true)
        }
    }

    /// What a row shows as its time left: of its work or its checks, or else of its pull request in a merge queue, the
    /// longest of them. Nil when it shows none.
    public func shownLeft(now: Instant) -> ShownProgress? {
        if let shown = shownProgress(now: now), shown.secondsLeft != nil { return shown }
        if let shown = stoppedProgress(now: now), shown.secondsLeft != nil { return shown }
        if state == .ended { return nil }
        let queued = forge.flatMap(\.pulls)
            .filter { ($0.polledAt?.seconds(to: now) ?? 0) < checksKnownFor }
            .compactMap { $0.queueLeft(now: now) }.max()
        return queued.map { ShownProgress(source: .checks, secondsLeft: $0) }
    }

    /// Where it stopped in its list, with the time left of what still goes on.
    public func stoppedProgress(now: Instant) -> ShownProgress? {
        guard hasUnfinishedTasks(now: now) else { return nil }
        var shown = shownTasks(nil)
        (shown.isOld, shown.isStopped) = (true, true)
        addLeft(to: &shown, now: now)
        return shown
    }

    /// The bar over its list of tasks in its details: that of the lists while it works, and a gray one when it
    /// stopped before the list was done. Nil while a report shows, which has a bar of its own.
    public func tasksBar(now: Instant) -> ShownProgress? {
        if reportToShow(now: now) != nil { return nil }
        // The checks are with the repositories, and the list is all done.
        return stoppedProgress(now: now) ?? shownProgress(now: now).flatMap { $0.isOfChecks ? nil : $0 }
    }

    private func listOrReport(now: Instant) -> ShownProgress? {
        // In another state the list says where it stopped, not what goes on.
        let step = state == .working ? tasks.current : nil
        let report = reportToShow(now: now)
        guard let report else { return step.map(shownTasks) }
        guard let step else { return shown(report, now: now) }
        var shown = shownTasks(step)
        // A report that is out of date gives way to the list.
        if isProgressOutdated(now: now) { return shown }
        shown.source = .both
        // The list counts for the share only when it is true, and work of it that goes on is not all done.
        if shown.isOld || report.percent.map({ $0 < 100 }) == true {
            (shown.percent, shown.isGuess) = (report.share, report.isGuess)
        }
        shown.secondsLeft = reportedLeft(now: now)
        let said = shown.isOld ? report.current : progressAt.orOldest >= tasksAt.orOldest ? report.now : ""
        if !said.isEmpty { (shown.step, shown.isStepReported, shown.since) = (said, true, progressAt) }
        return shown
    }

    private func shownTasks(_ step: SessionTask?) -> ShownProgress {
        let done = tasks.completed
        return ShownProgress(
            source: .tasks, percent: done * 100 / tasks.count, done: done, total: tasks.count, step: step?.text ?? "",
            isOld: tasksMayBeOutOfDate, since: step?.startedAt,
            steps: tasks.count <= ShownProgress.mostDrawnSteps ? tasks.map(\.status) : [])
    }

    private func shown(_ report: SessionProgress, now: Instant) -> ShownProgress {
        ShownProgress(
            source: .report, percent: report.share, isGuess: report.isGuess, done: report.done,
            total: report.total, step: report.current, isStepReported: true, isOld: isProgressOutdated(now: now),
            since: progressAt, secondsLeft: reportedLeft(now: now))
    }
}
