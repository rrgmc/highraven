import Foundation

/// What kind of thing happened.
public enum ActivityKind: String, Sendable {
    /// The session opened or resumed.
    case start
    /// Its state changed, or it moved again after being possibly stuck.
    case state
    case stuck
    case summary
    /// The collector sent a notice.
    case notice
    case end
    // The details, which only a timeline has.
    /// It asked me something, or its turn failed.
    case need
    /// It finished steps of its list of tasks.
    case steps
    /// It linked a pull request.
    case pull
    /// It pushed a tag.
    case tag
    /// Its context was compacted.
    case compact
}

/// One entry of a session's timeline, or of the activity feed.
public struct Activity: Hashable, Sendable {
    /// Its place, for the next page; treat it as opaque.
    public var cursor = ""
    public var time: Instant?
    public var kind = ActivityKind.state
    /// After it.
    public var state = SessionState.unknown
    /// That state is a guess.
    public var isInferred = false
    /// Before it, for `ActivityKind.state`.
    public var from: SessionState?
    /// For `ActivityKind.state`: a prompt of mine changed it.
    public var isMyPrompt = false
    public var summary = ""
    public var summarySource = SummarySource.notSaid
    /// How it started, why it or a wait on CI ended, or a notice's kind.
    public var detail = ""
    /// For a notice and a need: what the session waited on.
    public var question = ""
    /// For a notice and a need: what it waited for, as `Needs.reason` has it.
    public var reason = ""
    /// For a notice and a need: why the turn failed.
    public var failure: Failure?
    /// For a need: the tool that waits for my approval.
    public var tool = ""
    /// For `ActivityKind.steps`: their texts.
    public var steps: [String] = []
    /// For `ActivityKind.pull`: its address.
    public var pull = ""
    /// The same, only in `since(look:in:forge:)`.
    public var isMerged = false
    /// For `ActivityKind.tag`: "github.com/example/shop", and its name.
    public var repo = ""
    public var tag = ""
    /// For a notice that tells of it.
    public var status = SessionStatus()
    /// What an entry in the background waits on.
    public var subagents = 0
    public var waitPr = ""
    public var background = false
    /// The session, as it is now.
    public var sessionId = ""
    public var title = ""
    public var project = ""
    public var machine = ""
    public var account = ""

    public init() {}

    public init(json: JSONObject) {
        cursor = json.text("cursor")
        time = json.time("time")
        kind = json.named("kind") ?? .state
        state = json.named("state") ?? .unknown
        isInferred = json.flag("inferred")
        from = json.named("from")
        isMyPrompt = json.flag("my_prompt")
        summary = json.text("summary")
        summarySource = json.named("summary_source") ?? .notSaid
        detail = json.text("detail")
        question = json.text("question")
        reason = json.text("reason")
        failure = json.objectOrNil("failure").map(Failure.init(json:))
        tool = json.text("tool")
        steps = json.texts("steps")
        pull = json.text("pull")
        repo = json.text("repo")
        tag = json.text("tag")
        status = SessionStatus(json: json.object("status"))
        subagents = json.int("subagents")
        waitPr = json.text("wait_pr")
        background = json.flag("background")
        sessionId = json.text("session")
        title = json.text("title")
        project = json.text("project")
        machine = json.text("machine")
        account = json.text("account")
    }
}

extension Activity {
    /// What happened since I looked at a session, for its details: the steps that it finished in one entry, the
    /// pull requests that it linked or that were merged, what it asked, and its newest summary (docs/protocol.md,
    /// "Since I last looked"). `entries` are of its timeline, newest first. Empty when I never looked.
    public static func since(look: Instant?, in entries: [Activity], forge: [RepoStatus]) -> [Activity] {
        guard let look else { return [] }
        var merged: [Activity] = []
        for pull in forge.flatMap(\.pulls) where pull.state == "merged" {
            guard (pull.mergedAt ?? pull.mergeSeenAt).orOldest > look, !merged.contains(where: { $0.pull == pull.url })
            else { continue }
            var one = Activity()
            (one.kind, one.pull, one.isMerged) = (.pull, pull.url, true)
            merged.append(one)
        }
        var steps = Activity()
        steps.kind = .steps
        var pulls: [Activity] = []
        var needs: [Activity] = []
        var summary: Activity?
        for entry in entries.reversed() where entry.time.orOldest > look {
            switch entry.kind {
            case .steps: steps.steps += entry.steps
            case .pull: if !merged.contains(where: { $0.pull == entry.pull }) { pulls.append(entry) }
            case .summary: summary = entry
            case .need:
                let asks = entry.failure == nil && (!entry.question.isEmpty || entry.reason == Needs.planReason)
                if asks, !needs.contains(where: { $0.question == entry.question && $0.reason == entry.reason }) {
                    needs.append(entry)
                }
            case .start, .state, .stuck, .notice, .end, .tag, .compact: break
            }
        }
        return (steps.steps.isEmpty ? [] : [steps]) + pulls + merged + needs + (summary.map { [$0] } ?? [])
    }
}

/// A page of entries, newest first: the answer of `GET /activity`, and part of a timeline.
public struct ActivityPage: Hashable, Sendable {
    public var entries: [Activity]
    /// The `before` of the next page; empty on the last one.
    public var more: String
    /// The log has nothing older. Nil when nothing was deleted yet.
    public var logStart: Instant?

    public init(entries: [Activity] = [], more: String = "", logStart: Instant? = nil) {
        self.entries = entries
        self.more = more
        self.logStart = logStart
    }

    public init(json: JSONObject) {
        entries = json.objects("entries").map(Activity.init(json:))
        more = json.text("more")
        logStart = json.time("log_start")
    }
}

/// How a session spent a day, by the collector's own clock and time zone.
public struct WorkDay: Hashable, Sendable {
    public var day: LocalDate
    public var times: WorkTimes

    public init(day: LocalDate, times: WorkTimes) {
        self.day = day
        self.times = times
    }
}

/// A page of one session's timeline: the answer of `GET /sessions/{id}/history`.
public struct SessionHistory: Hashable, Sendable {
    public var page: ActivityPage
    /// The session is older than what the log still has.
    public var isStartCut: Bool
    /// Newest first, without the days that it did not live in.
    public var days: [WorkDay]

    public init(page: ActivityPage = ActivityPage(), isStartCut: Bool = false, days: [WorkDay] = []) {
        self.page = page
        self.isStartCut = isStartCut
        self.days = days
    }

    public init(json: JSONObject) {
        page = ActivityPage(json: json)
        isStartCut = json.flag("start_is_cut")
        days = json.objects("days").compactMap { one in
            LocalDate(text: one.text("day")).map { WorkDay(day: $0, times: WorkTimes(json: one)) }
        }
    }
}
