import Foundation

/// What a session is doing (docs/protocol.md, "States").
public enum SessionState: String, CaseIterable, Sendable {
    /// Open, no turn yet.
    case idle
    case working
    /// Blocked on me.
    case needsInput = "needs_input"
    /// The turn ended with nothing more to say.
    case finished
    /// The turn ended, and work goes on.
    case background
    case error
    case ended
    /// Also a state that only a newer collector knows.
    case unknown
}

public enum TitleSource: String, Sendable {
    case notSaid = ""
    case prompt, custom
}

public enum SummarySource: String, Sendable {
    case notSaid = ""
    case auto, manual
}

/// Where what is known of a state comes from (docs/protocol.md, "How it is known").
public enum EventOrigin: String, Sendable {
    case notSaid = ""
    case hook, `protocol`, timer, text, process, liveness
}

public enum Confidence: String, Sendable {
    case notSaid = ""
    case announced
    /// A guess.
    case inferred
}

// The longest texts that are kept, in characters.
private let maxId = 200
private let maxWord = 100
private let maxReason = 40
private let maxRepo = 300
private let maxSha = 64
private let maxOption = 80
private let maxOptions = 10

/// What a session waits on me for.
public struct Needs: Hashable, Sendable {
    static let planReason = "plan"
    public static let approvalReason = "approval"

    /// "approval", "plan" (one to approve), "question", "confirmation", "auth", "other", or an agent's
    /// own with its name before it.
    public var reason = "other"
    /// The question, when there is one.
    public var message = ""
    public var tool = ""
    public var subagentId = ""
    /// Nothing stops for it, so it waits while work goes on.
    public var canWait = false
    /// The names of the answers that it offers, without what they mean.
    public var options: [String] = []
    /// How many are asked at once, when more than the one in `message`.
    public var questions = 0

    public init() {}

    public init(json: JSONObject) {
        let said = cleanName(json.text("reason"), maxLength: maxWord)
        reason = said.isEmpty ? "other" : said
        message = cleanLine(json.text("message"))
        tool = cleanName(json.text("tool"), maxLength: maxId)
        subagentId = cleanName(json.text("subagent_id"), maxLength: maxId)
        canWait = json.flag("can_wait")
        options = Array(
            json.texts("options").map { cleanLine($0, maxLength: maxOption) }.filter { !$0.isEmpty }.prefix(maxOptions))
        let asked = json.int("questions")
        questions = asked > 1 ? asked : 0
    }

    /// It has a plan to approve, which stays on its computer.
    public var isPlan: Bool { reason == Self.planReason }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("reason", reason)
        json.say("message", message)
        json.say("tool", tool)
        json.say("subagent_id", subagentId)
        json.say("can_wait", canWait)
        json.say("options", options)
        json.say("questions", questions)
        return json
    }
}

/// Why a turn ended with an error, as far as it is known (docs/protocol.md, "Why a turn failed").
public struct Failure: Hashable, Sendable {
    /// The account has used up what its plan allows.
    static let limitReason = "limit"

    /// "limit", "too_many", "sign_in", "billing", "server", "model", "too_long", "refused", or one that
    /// only a newer watcher knows, which says nothing here.
    public var reason = ""
    /// For a limit: "five_hours", "week" or "model_week", when it is known which.
    public var limit = ""
    /// For a limit: when it is over.
    public var until: Instant?

    public init() {}

    public init(json: JSONObject) {
        reason = cleanName(json.text("reason"), maxLength: maxReason)
        guard reason == Self.limitReason else { return }
        limit = cleanName(json.text("limit"), maxLength: maxReason)
        until = json.time("until")
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("reason", reason)
        json.say("limit", limit)
        json.say("until", until)
        return json
    }
}

/// One repository that a session works in.
public struct Repo: Hashable, Sendable {
    /// Relative to the session's folder: "." is the folder itself.
    public var dir = ""
    /// "github.com/example/shop"; empty when not known
    public var repo = ""
    /// Empty when the head is detached.
    public var branch = ""
    public var headSha = ""
    public var touchedAt: Instant?
    /// When the session last edited a file or committed there, not only looked.
    public var changedAt: Instant?
    /// Not the main checkout, as far as is known.
    public var isWorktree = false
    /// Where the head was at first: while it is still there, the session has committed nothing.
    public var firstSha = ""

    public init() {}

    public init(json: JSONObject) {
        dir = cleanName(json.text("dir"), maxLength: maxId)
        repo = cleanName(json.text("repo"), maxLength: maxRepo)
        branch = cleanName(json.text("branch"), maxLength: maxRepo)
        headSha = cleanName(json.text("head_sha"), maxLength: maxSha)
        touchedAt = json.time("touched_at")
        changedAt = json.time("changed_at")
        isWorktree = json.flag("worktree")
        firstSha = cleanName(json.text("first_sha"), maxLength: maxSha)
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("dir", dir)
        json.say("repo", repo)
        json.say("branch", branch)
        json.say("head_sha", headSha)
        json.say("touched_at", touchedAt)
        json.say("changed_at", changedAt)
        json.say("worktree", isWorktree)
        json.say("first_sha", firstSha)
        return json
    }
}

/// A pull or merge request that a session linked.
public struct PullLink: Hashable, Sendable {
    public var url: String
    public var repo: String
    public var number: Int
    /// The last time.
    public var linkedAt: Instant?

    public init(url: String, repo: String, number: Int, linkedAt: Instant? = nil) {
        self.url = url
        self.repo = repo
        self.number = number
        self.linkedAt = linkedAt
    }

    public init(json: JSONObject) {
        url = json.text("url")
        repo = json.text("repo")
        number = json.int("number")
        linkedAt = json.time("linked_at")
    }

    public var json: JSONObject {
        var json: JSONObject = ["url": .text(url), "repo": .text(repo), "number": .integer(number)]
        json.say("linked_at", linkedAt)
        return json
    }
}

/// A tag that a session pushed, which as a rule names a release.
public struct TagLink: Hashable, Sendable {
    public var repo: String
    public var name: String
    public var linkedAt: Instant?

    public init(repo: String, name: String, linkedAt: Instant? = nil) {
        self.repo = repo
        self.name = name
        self.linkedAt = linkedAt
    }

    /// Nil for one whose names cannot be in an address as they are.
    public init?(json: JSONObject) {
        repo = trimmed(json.text("repo"))
        name = trimmed(json.text("name"))
        guard isRepoName(repo) && isTagName(name) else { return nil }
        linkedAt = json.time("linked_at")
    }

    public var json: JSONObject {
        var json: JSONObject = ["repo": .text(repo), "name": .text(name)]
        json.say("linked_at", linkedAt)
        return json
    }
}

/// A session's context size and its token use so far, its subagents' included.
public struct Tokens: Hashable, Sendable {
    public var model = ""
    /// Of the last reply.
    public var context = 0
    /// Of the model; 0 when not known.
    public var window = 0
    public var input = 0
    public var cacheWrite = 0
    public var cacheRead = 0
    public var output = 0
    /// How hard the model thinks: "medium". Empty when it is not known.
    public var effort = ""

    public init() {}

    public init(json: JSONObject) {
        func count(_ key: String) -> Int { max(0, json.integer(key)) }
        model = cleanName(json.text("model"), maxLength: maxWord)
        context = count("context")
        window = count("window")
        input = count("input")
        cacheWrite = count("cache_write")
        cacheRead = count("cache_read")
        output = count("output")
        effort = cleanName(json.text("effort"), maxLength: maxWord)
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("model", model)
        json.say("context", context)
        json.say("window", window)
        json.say("input", input)
        json.say("cache_write", cacheWrite)
        json.say("cache_read", cacheRead)
        json.say("output", output)
        json.say("effort", effort)
        return json
    }
}

/// How a stretch of a session's life was spent, in seconds.
public struct WorkTimes: Hashable, Sendable {
    public var worked: Int
    /// For my answer: a question, a permission or an error.
    public var waiting: Int
    public var idle: Int
    /// The part of `worked` while only subagents or its own tasks ran.
    public var background: Int

    public init(worked: Int = 0, waiting: Int = 0, idle: Int = 0, background: Int = 0) {
        self.worked = worked
        self.waiting = waiting
        self.idle = idle
        self.background = background
    }

    public init(json: JSONObject) {
        worked = json.integer("worked_seconds")
        waiting = json.integer("waiting_seconds")
        idle = json.integer("idle_seconds")
        background = json.integer("background_seconds")
    }

    public var isEmpty: Bool { worked == 0 && waiting == 0 && idle == 0 }
}

/// How long a session rested since its list of tasks began: all that is no working time
/// (docs/protocol.md, "When a list of tasks may end").
public struct TasksRest: Hashable, Sendable {
    /// Longer than any rest, and short enough to reckon with in milliseconds.
    fileprivate static let most = 1_000_000_000

    /// Seconds, while it was at the steps that are finished.
    public var done = 0
    /// Since then, in the rests that are over.
    public var step = 0
    /// When the rest that goes on now began.
    public var since: Instant?

    public init() {}

    init(json: JSONObject) {
        done = min(max(json.integer("tasks_rest_seconds"), 0), Self.most)
        step = min(max(json.integer("step_rest_seconds"), 0), Self.most)
        since = json.time("rest_since")
    }
}

/// How long a list of tasks may still take once the step in progress has taken `after`, by the lists that are
/// over: half of those took between `least` and `most` from then on. In seconds of work (docs/protocol.md, "When a
/// list of tasks may end").
public struct TasksEstimate: Hashable, Sendable {
    public var after = 0
    public var least = 0
    public var most = 0

    public init() {}

    init(json: JSONObject) {
        func seconds(_ key: String) -> Int { min(max(json.integer(key), 0), TasksRest.most) }
        (after, least, most) = (seconds("after"), seconds("least"), seconds("most"))
    }

    var json: JSONObject { ["after": .integer(after), "least": .integer(least), "most": .integer(most)] }
}

/// One session, as `GET /sessions` and the live stream give it. A text that is empty, a time that is
/// nil and a count of 0 say nothing.
///
/// What an agent can report (`capabilities`) and its own data are not read, as nothing here shows them.
public struct Session: Hashable, Sendable, Identifiable {
    /// `waitPr` when it waits on CI for a pull request that is not known.
    public static let waitOnCI = "ci"
    /// `waitPr` when it waits on a run of CI that no pull request is known to hold.
    public static let waitOnRun = "run"

    /// Treat it as opaque.
    public var id: String
    public var agent = ""
    public var agentVersion = ""
    public var machine = ""
    /// Its name, as the collector has it; empty while it has none.
    public var account = ""
    public var accountId = ""
    /// Where it is signed in on that machine.
    public var accountPlace = ""
    public var project = ""
    public var cwd = ""
    /// Mine, when I renamed it.
    public var title = ""
    /// Of its agent's own title.
    public var titleSource = TitleSource.notSaid
    /// I gave it its title, and only High Raven knows that one (docs/protocol.md, "My own titles").
    public var isRenamed = false
    /// Of one that I renamed: what its agent calls it. Empty when that has no title for it.
    public var originalTitle = ""
    public var state = SessionState.unknown
    public var stateSince: Instant?
    /// The agent's own name of the event that led to the state.
    public var stateEvent = ""
    public var stateOrigin = EventOrigin.notSaid
    public var stateConfidence = Confidence.notSaid
    /// When that event happened, for a state that the silence after it led to.
    public var stateEventAt: Instant?
    /// While it needs input, and in the background for a question that can wait.
    public var needs: Needs?
    /// It works only on a report, and the question that it waited with is still open.
    public var stillAsks = false
    /// Why its last turn failed, while the state is an error and its agent says why.
    public var failure: Failure?
    /// Running now.
    public var subagents = 0
    /// Those that run, and that ended a short while ago, by their start. `subagents` can be more.
    public var subagentRuns: [SubagentRun] = []
    /// Nil when it is not known.
    public var cache: ContextCache?
    /// The CI wait: an address, `waitOnCI`, `waitOnRun`, or empty.
    public var waitPr = ""
    /// Something else that the last turn started goes on.
    public var background = false
    public var waitSince: Instant?
    /// Nil for a session that is known only from a summary.
    public var startedAt: Instant?
    public var lastEventAt: Instant?
    public var lastPromptAt: Instant?
    /// The last one of mine: the other can be one of its own.
    public var myPromptAt: Instant?
    public var summary = ""
    public var summaryAt: Instant?
    public var summarySource = SummarySource.notSaid
    /// How often it sends one, or 0, and when that ends by itself.
    public var summaryEverySeconds = 0
    public var summaryUntil: Instant?
    /// When its summaries went on after a pause, if none came since: the next is due one interval after it.
    public var summaryResumedAt: Instant?
    /// The last one that it reported.
    public var progress: SessionProgress?
    public var progressAt: Instant?
    /// The same of its reports.
    public var progressResumedAt: Instant?
    /// Most recently touched first.
    public var repos: [Repo] = []
    /// Most recently linked first.
    public var pulls: [PullLink] = []
    /// Most recently pushed first.
    public var tags: [TagLink] = []
    /// What GitHub and GitLab say about them.
    public var forge: [RepoStatus] = []
    public var tokens: Tokens?
    public var open = OpenLinks()
    /// The list that the agent keeps of its work.
    public var tasks: [SessionTask] = []
    /// When the agent last changed it.
    public var tasksAt: Instant?
    /// When it last sent the same one again, since then.
    public var tasksConfirmedAt: Instant?
    /// When this list began.
    public var tasksSince: Instant?
    /// What the pace of its steps leaves out.
    public var tasksRest = TasksRest()
    /// For the step in progress, the lowest `after` first. Empty while too few lists are over.
    public var tasksEstimates: [TasksEstimate] = []
    /// When the context of its own agent was last compacted.
    public var compactedAt: Instant?
    /// The oldest news of it that I have not seen. Nil when there is none (docs/protocol.md, "Seen and unseen").
    public var unseenSince: Instant?
    /// How far I have seen it, by the clock of its computer. Nil when I never looked.
    public var seenUntil: Instant?
    /// What the collector's watcher cannot read of it.
    public var unreadable: [String] = []
    /// What it is doing.
    public var status = SessionStatus()
    /// How its pull requests or its branch stand. Nil when there is nothing to do or to tell.
    public var work: WorkStatus?
    /// The ID of what it needs me for. Empty when it does not.
    public var wait = ""
    /// How much I let it disturb me. Nil for the default level.
    public var attention: SessionAttention?
    /// The IDs of the switches that I turned on.
    public var switches: [String] = []
    /// Possibly.
    public var isStuck = false
    public var isStale = false
    public var isArchived = false
    public var category = SessionCategory()
    public var times = WorkTimes()

    /// One of which nothing else is known.
    public init(id: String) {
        self.id = id
    }

    public init(json: JSONObject) {
        id = json.text("id")
        agent = json.text("agent")
        agentVersion = json.text("agent_version")
        machine = json.text("machine")
        account = json.text("account")
        accountId = json.text("account_id")
        accountPlace = json.text("account_place")
        project = json.text("project")
        cwd = json.text("cwd")
        title = json.text("title")
        titleSource = json.named("title_source") ?? .notSaid
        isRenamed = json.flag("renamed")
        originalTitle = isRenamed ? json.text("original_title") : ""
        state = json.named("state") ?? .unknown
        stateSince = json.time("state_since")
        stateEvent = json.text("state_event")
        stateOrigin = json.named("state_origin") ?? .notSaid
        stateConfidence = json.named("state_confidence") ?? .notSaid
        stateEventAt = json.time("state_event_at")
        needs = json.objectOrNil("needs").map(Needs.init(json:))
        stillAsks = json.flag("still_asks")
        failure = json.objectOrNil("failure").map(Failure.init(json:))
        subagents = json.int("subagents")
        subagentRuns = json.objects("subagent_runs").map(SubagentRun.init(json:))
        cache = json.objectOrNil("cache").flatMap(ContextCache.init(json:))
        waitPr = json.text("wait_pr")
        background = json.flag("background")
        waitSince = json.time("wait_since")
        startedAt = json.time("started_at")
        lastEventAt = json.time("last_event_at")
        lastPromptAt = json.time("last_prompt_at")
        myPromptAt = json.time("my_prompt_at")
        summary = json.text("summary")
        summaryAt = json.time("summary_at")
        summarySource = json.named("summary_source") ?? .notSaid
        summaryEverySeconds = SessionProgress.seconds(json.int("summary_every_seconds"))
        summaryUntil = summaryEverySeconds > 0 ? json.time("summary_until") : nil
        summaryResumedAt = json.time("summary_resumed_at")
        progress = SessionProgress(json: json.object("progress"))
        progressAt = progress == nil ? nil : json.time("progress_at")
        progressResumedAt = progress == nil ? nil : json.time("progress_resumed_at")
        repos = json.objects("repos").map(Repo.init(json:))
        pulls = json.objects("pulls").map(PullLink.init(json:))
        tags = json.objects("tags").compactMap(TagLink.init(json:))
        forge = json.objects("forge").map(RepoStatus.init(json:))
        tokens = json.objectOrNil("tokens").map(Tokens.init(json:))
        open = OpenLinks(json: json.object("open"))
        tasks = SessionTask.list(from: json.objects("tasks"))
        tasksAt = tasks.isEmpty ? nil : json.time("tasks_at")
        tasksConfirmedAt = tasks.isEmpty ? nil : json.time("tasks_confirmed_at")
        tasksSince = tasks.isEmpty ? nil : json.time("tasks_since")
        tasksRest = tasks.isEmpty ? TasksRest() : TasksRest(json: json)
        tasksEstimates = tasks.isEmpty ? [] : json.objects("tasks_estimates").map(TasksEstimate.init(json:))
        compactedAt = json.time("compacted_at")
        unseenSince = json.time("unseen_since")
        seenUntil = json.time("seen_until")
        unreadable = json.texts("unreadable")
        status = SessionStatus(json: json.object("status"))
        let stands = WorkStatus(json: json.object("work"))
        work = stands.kind == .unknown ? nil : stands
        wait = json.text("wait")
        attention = json.objectOrNil("attention").map(SessionAttention.init(json:))
        switches = json.texts("switches").distinct { $0 }
        isStuck = json.flag("stuck")
        isStale = json.flag("stale")
        isArchived = json.flag("archived")
        category = SessionCategory(json: json.object("category"))
        times = WorkTimes(json: json)
        // A newer collector may tell one that is not known here.
        if status.kind == .unknown { status = statusFromState }
    }

    /// The answer of `GET /sessions`. One without an ID could not be found again, and is left out.
    public static func list(from answer: JSONObject) -> [Session] {
        answer.objects("sessions").map(Session.init(json:)).filter { !$0.id.isEmpty }
    }

    /// As the collector writes it, for the copy that is kept on the device.
    public var json: JSONObject {
        var json: JSONObject = ["category": .object(category.json)]
        json.say("id", id)
        json.say("agent", agent)
        json.say("agent_version", agentVersion)
        json.say("machine", machine)
        json.say("account", account)
        json.say("account_id", accountId)
        json.say("account_place", accountPlace)
        json.say("project", project)
        json.say("cwd", cwd)
        json.say("title", title)
        json.say("title_source", titleSource.rawValue)
        json.say("renamed", isRenamed)
        json.say("original_title", originalTitle)
        json.say("state", state.rawValue)
        json.say("state_since", stateSince)
        json.say("state_event", stateEvent)
        json.say("state_origin", stateOrigin.rawValue)
        json.say("state_confidence", stateConfidence.rawValue)
        json.say("state_event_at", stateEventAt)
        json["needs"] = needs.map { .object($0.json) }
        json.say("still_asks", stillAsks)
        json["failure"] = failure.map { .object($0.json) }
        json.say("subagents", subagents)
        json.say("subagent_runs", subagentRuns.map(\.json))
        json["cache"] = cache.map { .object($0.json) }
        json.say("wait_pr", waitPr)
        json.say("background", background)
        json.say("wait_since", waitSince)
        json.say("started_at", startedAt)
        json.say("last_event_at", lastEventAt)
        json.say("last_prompt_at", lastPromptAt)
        json.say("my_prompt_at", myPromptAt)
        json.say("summary", summary)
        json.say("summary_at", summaryAt)
        json.say("summary_source", summarySource.rawValue)
        if summaryEverySeconds > 0 { json["summary_every_seconds"] = .integer(summaryEverySeconds) }
        json.say("summary_until", summaryUntil)
        json.say("summary_resumed_at", summaryResumedAt)
        if let progress { json["progress"] = .object(progress.json) }
        json.say("progress_at", progressAt)
        json.say("progress_resumed_at", progressResumedAt)
        json.say("repos", repos.map(\.json))
        json.say("pulls", pulls.map(\.json))
        json.say("tags", tags.map(\.json))
        json.say("forge", forge.map(\.json))
        json["tokens"] = tokens.map { .object($0.json) }
        json["open"] = open.json.nonEmpty
        json.say("tasks", tasks.map(\.json))
        json.say("tasks_at", tasksAt)
        json.say("tasks_confirmed_at", tasksConfirmedAt)
        json.say("tasks_since", tasksSince)
        json.say("tasks_rest_seconds", tasksRest.done)
        json.say("step_rest_seconds", tasksRest.step)
        json.say("rest_since", tasksRest.since)
        json.say("tasks_estimates", tasksEstimates.map(\.json))
        json.say("compacted_at", compactedAt)
        json.say("unseen_since", unseenSince)
        json.say("seen_until", seenUntil)
        json.say("unreadable", unreadable)
        json["status"] = status.kind == .unknown ? nil : .object(status.json)
        json["work"] = work.map { .object($0.json) }
        json.say("wait", wait)
        json["attention"] = attention.map { .object($0.json) }
        json.say("switches", switches)
        json.say("stuck", isStuck)
        json.say("stale", isStale)
        json.say("archived", isArchived)
        json.say("worked_seconds", times.worked)
        json.say("waiting_seconds", times.waiting)
        json.say("idle_seconds", times.idle)
        json.say("background_seconds", times.background)
        return json
    }

    /// It may wait for me: a guess, where the agent does not say so.
    public var mayNeedInput: Bool { state == .needsInput && stateConfidence == .inferred }

    /// It stopped for a permission to use a tool. Never of a guess, nor of a plan to approve, which is more like
    /// a question.
    public var needsApproval: Bool {
        state == .needsInput && !mayNeedInput && needs?.reason == Needs.approvalReason
    }

    public var isUnseen: Bool { unseenSince != nil }

    /// It asked something, and goes on without the answer for now.
    public var asksMeanwhile: Bool { state == .background && needs != nil }

    /// It was asked something after its summary was written.
    public var isSummaryOutdated: Bool { !summary.isEmpty && summaryAt.orOldest < lastPromptAt.orOldest }

    /// The agent may have lost its list of tasks with its context (docs/protocol.md, "How old a list of
    /// tasks is").
    public var tasksMayBeOutOfDate: Bool {
        compactedAt.map { !tasks.areOver && $0 >= tasksAt.orOldest && $0 >= tasksConfirmedAt.orOldest } ?? false
    }

    /// How long its list of tasks may still take, in seconds, by the lists that are over (docs/protocol.md, "When a
    /// list of tasks may end"). Nil while it rests, with too few lists to go by, or with a list that may be out of
    /// date.
    public func listLeft(now: Instant) -> (least: Int, most: Int)? {
        guard state == .working || state == .background, tasksRest.since == nil, !tasks.areOver, !tasksMayBeOutOfDate
        else { return nil }
        let begun = tasks.current?.startedAt ?? tasksAt.orOldest
        let worked = max(0, begun.seconds(to: now) - tasksRest.step)
        guard let latest = tasksEstimates.last(where: { $0.after <= worked }) else { return nil }
        let since = worked - latest.after
        // Without any left, it takes longer than all that it could go by.
        return latest.most > since ? (least: max(0, latest.least - since), most: latest.most - since) : nil
    }

    /// How it has spent its life until now: the collector counted up to when it told of it, at
    /// `receivedAt`.
    public func times(until now: Instant, receivedAt: Instant) -> WorkTimes {
        let since = receivedAt.seconds(to: now)
        var times = times
        guard since > 0, startedAt != nil else { return times }
        switch state {
        case .working where !isStuck:
            times.worked &+= since
        case .background where (subagents > 0 || background) && !isStuck:
            times.worked &+= since
            times.background &+= since
        case .needsInput, .error:
            times.waiting &+= since
        // A finished turn asked nothing.
        case .working, .background, .finished, .idle, .unknown:
            times.idle &+= since
        case .ended:
            break
        }
        return times
    }
}
