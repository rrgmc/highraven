import Foundation

/// One that a session started. What is not known is empty (docs/protocol.md, "Details").
public struct SubagentRun: Hashable, Sendable {
    public var id: String
    /// "Explore"
    public var type: String
    /// What it was started for, in a few words.
    public var task: String
    /// The subagent that started it. Empty for the session itself.
    public var parent: String
    public var effort: String
    public var startedAt: Instant?
    /// Nil while it runs.
    public var endedAt: Instant?

    init(json: JSONObject) {
        id = json.text("id")
        type = json.text("type")
        task = json.text("task")
        parent = json.text("parent")
        effort = json.text("effort")
        startedAt = json.time("started_at")
        endedAt = json.time("ended_at")
    }

    var json: JSONObject {
        var json: JSONObject = [:]
        json.say("id", id)
        json.say("type", type)
        json.say("task", task)
        json.say("parent", parent)
        json.say("effort", effort)
        json.say("started_at", startedAt)
        json.say("ended_at", endedAt)
        return json
    }
}

/// Until when the agent's service keeps the session's context, and what a prompt after that writes again.
public struct ContextCache: Hashable, Sendable {
    public var until: Instant
    /// 0 when not known.
    public var tokens: Int

    /// Nil without the time.
    init?(json: JSONObject) {
        guard let until = json.time("until") else { return nil }
        self.until = until
        tokens = max(0, json.integer("tokens"))
    }

    var json: JSONObject {
        var json: JSONObject = [:]
        json.say("until", until)
        json.say("tokens", tokens)
        return json
    }
}

/// The subagents of a session, as its details list them: the desktop's rules (src/ui/data/Subagents.cpp).
public struct Subagents: Hashable, Sendable {
    /// How many seconds one that ended stays.
    private static let stays = 300

    public struct Line: Hashable, Sendable {
        /// Its task, or its type when that is not known.
        public var name: String
        /// What else is known of it: "Explore · medium · 12 min".
        public var about: String
        /// How many subagents are above it.
        public var depth: Int
        /// It waits for my answer.
        public var asks: Bool
        public var isOver: Bool
    }

    /// Each under the one that started it, in the order of their starts. One whose parent is not listed any more
    /// stands by itself.
    public private(set) var lines: [Line] = []
    /// How many run too, of which nothing else is known.
    public private(set) var others = 0

    public init(of session: Session, now: Instant) {
        let runs = session.subagentRuns.filter { run in
            run.endedAt.map { now.milliseconds - $0.milliseconds <= Self.stays * 1000 } ?? true
        }
        func place(_ run: SubagentRun, _ depth: Int) {
            lines.append(Self.line(of: run, depth, session, now))
            for other in runs where other.parent == run.id && other.id != run.id { place(other, depth + 1) }
        }
        let listed = Set(runs.map(\.id))
        for run in runs where run.parent.isEmpty || !listed.contains(run.parent) { place(run, 0) }
        others = max(0, session.subagents - lines.count { !$0.isOver })
    }

    private static func line(of run: SubagentRun, _ depth: Int, _ session: Session, _ now: Instant) -> Line {
        let time = run.startedAt.map { Texts.duration(seconds: $0.seconds(to: run.endedAt ?? max(now, $0))) }
        return Line(
            name: [run.task, run.type].first { !$0.isEmpty } ?? "Subagent",
            about: [run.task.isEmpty ? "" : run.type, run.effort, time ?? ""].filter { !$0.isEmpty }
                .joined(separator: " · "),
            depth: depth, asks: run.endedAt == nil && session.needs?.subagentId == run.id,
            isOver: run.endedAt != nil)
    }
}
