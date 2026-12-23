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
    public var summary = ""
    public var summarySource = SummarySource.notSaid
    /// How it started, why it or a wait on CI ended, or a notice's kind.
    public var detail = ""
    /// For a notice: what the session waited on.
    public var question = ""
    /// For a notice: what it waited for, as `Needs.reason` has it.
    public var reason = ""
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
        summary = json.text("summary")
        summarySource = json.named("summary_source") ?? .notSaid
        detail = json.text("detail")
        question = json.text("question")
        reason = json.text("reason")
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
