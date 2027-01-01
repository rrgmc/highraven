import Foundation

// What GitHub and GitLab say about a session's repositories (docs/protocol.md, "Pull requests in a
// session").

/// The checks of a pull request or of a commit, counted.
public struct Checks: Hashable, Sendable {
    public struct Failing: Hashable, Sendable {
        public var name: String
        public var url: String

        public init(name: String, url: String) {
            self.name = name
            self.url = url
        }
    }

    /// One of them, or a stage of many. What is below `state` is only of one that runs.
    public struct Job: Hashable, Sendable {
        public var name = ""
        /// "passed", "failed", "running" or "queued"
        public var state = ""
        public var startedAt: Instant?
        /// The last time that it passed: 0 when it is not known.
        public var tookSeconds = 0
        /// Of a forge that tells its steps. Those of a stage are its jobs.
        public var stepsDone = 0
        public var steps = 0
        /// The one that goes on.
        public var step = ""

        public init() {}

        public init(json: JSONObject) {
            name = json.text("name")
            state = json.text("state")
            startedAt = json.time("started_at")
            tookSeconds = json.count("took_seconds")
            stepsDone = json.count("steps_done")
            steps = json.count("steps")
            step = json.text("step")
        }

        public var json: JSONObject {
            var json: JSONObject = [:]
            json.say("name", name)
            json.say("state", state)
            json.say("started_at", startedAt)
            json.say("took_seconds", tookSeconds)
            json.say("steps_done", stepsDone)
            json.say("steps", steps)
            json.say("step", step)
            return json
        }

        /// How much of it is done, in percent: by the time that it took, or else by its steps.
        public func share(now: Instant) -> Int {
            func percent(_ done: Int, of total: Int) -> Int { total > 0 ? min(max(done, 0), total) * 100 / total : 0 }
            if state == "passed" || state == "failed" { return 100 }
            guard state == "running" else { return 0 }
            if tookSeconds > 0, let startedAt { return percent(startedAt.seconds(to: now), of: tookSeconds) }
            return percent(stepsDone, of: steps)
        }
    }

    /// "passed", "failed", "running" or "queued"
    public var state = ""
    public var total = 0
    public var passed = 0
    public var failed = 0
    public var running = 0
    public var queued = 0
    public var skipped = 0
    /// Can be fewer than `failed`.
    public var failing: [Failing] = []
    /// From when they were polled. Nil when it is not known.
    public var etaSeconds: Int?
    /// They took longer than usual when they were polled.
    public var isOverdue = false
    /// By how much then. 0 when it is not known.
    public var overdueSeconds = 0
    /// Without the skipped ones, while some go on. None when they are too many for a bar.
    public var jobs: [Job] = []
    /// In place of `jobs` when they are too many: those of GitLab.
    public var stages: [Job] = []

    public init() {}

    public init(json: JSONObject) {
        state = json.text("state")
        total = json.count("total")
        passed = json.count("passed")
        failed = json.count("failed")
        running = json.count("running")
        queued = json.count("queued")
        skipped = json.count("skipped")
        failing = json.objects("failing").map { Failing(name: $0.text("name"), url: $0.text("url")) }
        etaSeconds = json.integerOrNil("eta_seconds") == nil ? nil : json.int("eta_seconds")
        isOverdue = json.flag("overdue")
        overdueSeconds = json.count("overdue_seconds")
        jobs = json.objects("jobs").map(Job.init(json:))
        stages = json.objects("stages").map(Job.init(json:))
    }

    /// They go on, or have yet to start.
    public var isRunning: Bool { running + queued > 0 }
    /// Skipped ones have no part.
    var counted: Int { passed + failed + running + queued }
    /// What a bar of them is made of. Empty when nobody said, as an older collector does not.
    var pieces: [Job] { jobs.isEmpty ? stages : jobs }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("state", state)
        json.say("total", total)
        json.say("passed", passed)
        json.say("failed", failed)
        json.say("running", running)
        json.say("queued", queued)
        json.say("skipped", skipped)
        json.say(
            "failing",
            failing.map { one in
                var json: JSONObject = [:]
                json.say("name", one.name)
                json.say("url", one.url)
                return json
            })
        if let etaSeconds { json["eta_seconds"] = .integer(etaSeconds) }
        json.say("overdue", isOverdue)
        json.say("overdue_seconds", overdueSeconds)
        json.say("jobs", jobs.map(\.json))
        json.say("stages", stages.map(\.json))
        return json
    }
}

/// A pull or merge request, as it was polled.
public struct PullStatus: Hashable, Sendable {
    public var url = ""
    public var number = 0
    public var title = ""
    /// "open", "merged" or "closed"; empty when it was never read
    public var state = ""
    public var isDraft = false
    public var headBranch = ""
    public var headSha = ""
    /// "approved", "changes_requested" or "review_required"
    public var review = ""
    /// "mergeable", "conflicting" or "unknown"
    public var mergeable = ""
    /// Its place in the merge queue, or 0.
    public var mergeQueue = 0
    /// Until it is merged, from `polledAt`. 0 when it is not known.
    public var mergeQueueSeconds = 0
    /// The session has commits for it that the forge does not have, so all this is of an older one.
    public var isUnpushed = false
    /// "no_access"
    public var status = ""
    public var checks: Checks?
    public var polledAt: Instant?
    /// The forge's own time, and when the collector first found it merged.
    public var mergedAt: Instant?
    public var mergeSeenAt: Instant?

    public init() {}

    public init(json: JSONObject) {
        mergedAt = json.time("merged_at")
        mergeSeenAt = json.time("merge_seen_at")
        url = json.text("url")
        number = json.int("number")
        title = json.text("title")
        state = json.text("state")
        isDraft = json.flag("draft")
        headBranch = json.text("head_branch")
        headSha = json.text("head_sha")
        review = json.text("review")
        mergeable = json.text("mergeable")
        mergeQueue = json.count("merge_queue")
        mergeQueueSeconds = json.count("merge_queue_seconds")
        isUnpushed = json.flag("unpushed")
        status = json.text("status")
        checks = json.checks()
        polledAt = json.time("polled_at")
    }

    public var isOpen: Bool { state == "open" }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("url", url)
        json.say("number", number)
        json.say("title", title)
        json.say("state", state)
        json.say("merged_at", mergedAt)
        json.say("merge_seen_at", mergeSeenAt)
        json.say("draft", isDraft)
        json.say("head_branch", headBranch)
        json.say("head_sha", headSha)
        json.say("review", review)
        json.say("mergeable", mergeable)
        json.say("merge_queue", mergeQueue)
        json.say("merge_queue_seconds", mergeQueueSeconds)
        json.say("unpushed", isUnpushed)
        json.say("status", status)
        json["checks"] = checks.map { .object($0.json) }
        json.say("polled_at", polledAt)
        return json
    }
}

/// The head commit of a repository whose branch has no pull request.
public struct CommitStatus: Hashable, Sendable {
    public var sha = ""
    /// Its failure is the branch's, not the session's.
    public var isOnDefaultBranch = false
    public var checks: Checks?
    /// "not_pushed" or "no_access"
    public var status = ""
    public var polledAt: Instant?

    public init() {}

    public init(json: JSONObject) {
        sha = json.text("sha")
        isOnDefaultBranch = json.flag("default")
        checks = json.checks()
        status = json.text("status")
        polledAt = json.time("polled_at")
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("sha", sha)
        json.say("default", isOnDefaultBranch)
        json["checks"] = checks.map { .object($0.json) }
        json.say("status", status)
        json.say("polled_at", polledAt)
        return json
    }
}

/// A tag that the session pushed, with the checks of the commit that it names.
public struct TagStatus: Hashable, Sendable {
    public var name = ""
    /// Its page on the forge.
    public var url = ""
    /// Empty until the forge has said.
    public var sha = ""
    public var checks: Checks?
    /// "not_pushed" or "no_access"
    public var status = ""
    public var polledAt: Instant?

    public init() {}

    public init(json: JSONObject) {
        name = json.text("name")
        url = json.text("url")
        sha = json.text("sha")
        checks = json.checks()
        status = json.text("status")
        polledAt = json.time("polled_at")
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("name", name)
        json.say("url", url)
        json.say("sha", sha)
        json["checks"] = checks.map { .object($0.json) }
        json.say("status", status)
        json.say("polled_at", polledAt)
        return json
    }
}

/// One of a session's repositories, found by `dir` and `repo`. One without a `dir` holds the pull
/// requests and tags of a repository that the session does not work in.
public struct RepoStatus: Hashable, Sendable {
    public var dir = ""
    public var repo = ""
    /// "token_failing", "no_access" or "not_pushed"
    public var status = ""
    /// Open ones first, then the newest.
    public var pulls: [PullStatus] = []
    public var commit: CommitStatus?
    /// The newest first.
    public var tags: [TagStatus] = []

    public init() {}

    public init(json: JSONObject) {
        dir = json.text("dir")
        repo = json.text("repo")
        status = json.text("status")
        pulls = json.objects("pulls").map(PullStatus.init(json:))
        commit = json.objectOrNil("commit").map(CommitStatus.init(json:))
        tags = json.objects("tags").map(TagStatus.init(json:))
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("dir", dir)
        json.say("repo", repo)
        json.say("status", status)
        json.say("pulls", pulls.map(\.json))
        json["commit"] = commit.map { .object($0.json) }
        json.say("tags", tags.map(\.json))
        return json
    }
}

extension [RepoStatus] {
    /// Whether a check failed that is the session's: not one of a pull request that is over, nor of a
    /// commit on the default branch.
    public var hasFailingChecks: Bool {
        func hasFailed(_ checks: Checks?) -> Bool { checks.map { $0.failed > 0 } ?? false }
        return contains { repo in
            (repo.commit.map { !$0.isOnDefaultBranch && hasFailed($0.checks) } ?? false)
                || repo.pulls.contains { $0.isOpen && hasFailed($0.checks) }
                || repo.tags.contains { hasFailed($0.checks) }
        }
    }
}

/// A token for GitHub or GitLab that the collector cannot use now, so that what the sessions show of
/// its repositories is old.
public struct ForgeTrouble: Hashable, Sendable {
    public var host: String
    /// "github" or "gitlab"
    public var kind: String
    /// None for the host's fallback.
    public var owners: [String]
    /// "rejected" or "rate_limited"
    public var trouble: String
    /// When the collector tries it again.
    public var until: Instant?

    /// The collector's token is not taken any more, so only a new one helps.
    public static let rejected = "rejected"
    public static let rateLimited = "rate_limited"

    /// The same for as long as it is the same trouble: each new try changes `until`.
    public var key: String { [host, kind, owners.joined(separator: ","), trouble].joined(separator: " ") }

    public init(host: String, kind: String, owners: [String], trouble: String, until: Instant? = nil) {
        self.host = host
        self.kind = kind
        self.owners = owners
        self.trouble = trouble
        self.until = until
    }

    public init(json: JSONObject) {
        host = json.text("host")
        kind = json.text("kind")
        owners = json.texts("owners")
        trouble = json.text("trouble")
        until = json.time("until")
    }

    /// The answer of `GET /forges`, and what the stream's `forges` has.
    public static func list(from answer: JSONObject) -> [ForgeTrouble] {
        answer.objects("troubles").map(ForgeTrouble.init(json:))
    }
}

extension JSONObject {
    fileprivate func count(_ key: String) -> Int { Swift.max(0, int(key)) }

    fileprivate func checks() -> Checks? { objectOrNil("checks").map(Checks.init(json:)) }
}
