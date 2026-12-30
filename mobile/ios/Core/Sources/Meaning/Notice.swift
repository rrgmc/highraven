import Foundation

/// Something the collector decided to tell me, as separate fields and never as finished text.
public struct Notice: Hashable, Sendable {
    /// Grows, and is never used again.
    public var id: Int
    /// "needs_input", "may_need_input", "error", "stuck", "ci_failed", "pr_merged", "pr_blocked",
    /// "ready_to_merge", "all_merged", "tag_passed", "pushed", "not_landed", or one of a newer collector
    public var kind: String
    public var time: Instant?
    public var sessionId: String
    public var title = ""
    public var project = ""
    public var machine = ""
    /// When the session waits on one.
    public var question = ""
    /// What the session waits for, as `Needs.reason` has it.
    public var reason = ""
    /// For the kinds that tell of it: which pull request, and why.
    public var status = WorkStatus()
    /// What began the wait, the same on every collector. Empty when it does not say.
    public var waitEventId = ""

    public init(id: Int, kind: String, time: Instant? = nil, sessionId: String) {
        self.id = id
        self.kind = kind
        self.time = time
        self.sessionId = sessionId
    }

    // Whether it has to be claimed is for computers: a viewer shows each notice that it gets.
    public init(json: JSONObject) {
        id = json.integer("id")
        kind = json.text("kind")
        time = json.time("time")
        sessionId = json.text("session")
        title = json.text("title")
        project = json.text("project")
        machine = json.text("machine")
        question = json.text("question")
        reason = json.text("reason")
        status = WorkStatus(json: json.object("status"))
        waitEventId = json.text("wait_event_id")
    }
}

/// The notices of the last hour that nobody has acted on.
public struct NoticeList: Hashable, Sendable {
    public var notices: [Notice]
    /// The ID of the last one there was, also when it is not among them.
    public var newest: Int

    public init(_ notices: [Notice], newest: Int) {
        self.notices = notices
        self.newest = newest
    }

    public init(json: JSONObject) {
        self.init(json.objects("notices").map(Notice.init(json:)), newest: json.integer("newest"))
    }
}
