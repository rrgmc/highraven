import Foundation

public enum WorkKind: String, Sendable {
    /// A pull request cannot go on.
    case pullBlocked = "pr_blocked"
    case readyToMerge = "ready_to_merge"
    /// It stopped, with work on a branch that has no pull request.
    case notLanded = "not_landed"
    /// It stopped, every pull request is merged, and nothing is left open.
    case merged
    case unknown
}

public enum WorkReason: String, Sendable {
    case notSaid = ""
    case checksFailed = "checks_failed"
    case conflict
    case changesRequested = "changes_requested"
    /// The branch is pushed.
    case noPull = "no_pr"
    case notPushed = "not_pushed"
}

/// How a session's pull requests and branch stand, as the collector works it out (docs/protocol.md, "Work").
/// It is never a part of the session's status.
public struct WorkStatus: Hashable, Sendable {
    public var kind: WorkKind
    public var reason: WorkReason
    /// The address of the pull request that it is about.
    public var pull: String
    /// For `WorkKind.notLanded`.
    public var branch: String
    /// The session stopped a while ago and left it so. Until then it may still see to it.
    public var isLeft: Bool

    public init(
        _ kind: WorkKind = .unknown, _ reason: WorkReason = .notSaid, pull: String = "", branch: String = "",
        isLeft: Bool = false
    ) {
        self.kind = kind
        self.reason = reason
        self.pull = pull
        self.branch = branch
        self.isLeft = isLeft
    }

    public init(json: JSONObject) {
        kind = json.named("kind") ?? .unknown
        reason = json.named("reason") ?? .notSaid
        pull = json.text("pull")
        branch = json.text("branch")
        isLeft = json.flag("left")
    }

    public var json: JSONObject {
        var json: JSONObject = ["kind": .text(kind.rawValue)]
        json.say("reason", reason.rawValue)
        json.say("pull", pull)
        json.say("branch", branch)
        json.say("left", isLeft)
        return json
    }
}
