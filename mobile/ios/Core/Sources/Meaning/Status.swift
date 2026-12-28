import Foundation

/// Whose move it is, in the order in which they are shown: what is mine to do first.
public enum StatusKind: String, CaseIterable, Sendable {
    /// It asks something, or its turn failed.
    case needsYou = "needs_you"
    /// It stopped, and its pull request cannot go on.
    case pullBlocked = "pr_blocked"
    case readyToMerge = "ready_to_merge"
    /// A pull request that is a draft, or has no check that passed.
    case yourTurn = "your_turn"
    /// It stopped, with work on a branch that has no pull request.
    case notLanded = "not_landed"
    /// It needs me, and I said that I see to it later.
    case setAside = "set_aside"
    /// It stopped, says that nothing is left to do, and offers to be archived in its own app.
    case readyToArchive = "ready_to_archive"
    /// Every pull request is merged, and nothing is left open.
    case merged
    /// On a forge, or on a review.
    case waiting
    case working
    case idle
    case ended
    case unknown

    /// Its place in that order.
    var rank: Int { Self.ranks[self, default: 0] }

    private static let ranks = Dictionary(uniqueKeysWithValues: allCases.enumerated().map { ($1, $0) })
}

public enum StatusReason: String, Sendable {
    case notSaid = ""
    case checksFailed = "checks_failed"
    case conflict
    case changesRequested = "changes_requested"
    /// In the merge queue.
    case queue
    /// They run, or the session waits on them.
    case checks
    /// Nobody has approved it yet.
    case review
    /// The forge has not worked out yet whether it can be merged.
    case forge
    /// Without checks, so that whether to merge is nobody's but mine to judge.
    case open
    case draft
    /// The branch is pushed.
    case noPull = "no_pr"
    case notPushed = "not_pushed"
}

/// Whose move it is, and why (docs/protocol.md, "Status").
public struct SessionStatus: Hashable, Sendable {
    public var kind: StatusKind
    public var reason: StatusReason
    /// The address of the pull request that the reason is about.
    public var pull: String
    /// For `StatusReason.noPull` and `StatusReason.notPushed`.
    public var branch: String

    public init(
        _ kind: StatusKind = .unknown, _ reason: StatusReason = .notSaid, pull: String = "", branch: String = ""
    ) {
        self.kind = kind
        self.reason = reason
        self.pull = pull
        self.branch = branch
    }

    public init(json: JSONObject) {
        kind = json.named("kind") ?? .unknown
        reason = json.named("reason") ?? .notSaid
        pull = json.text("pull")
        branch = json.text("branch")
    }

    public var json: JSONObject {
        var json: JSONObject = ["kind": .text(kind.rawValue)]
        json.say("reason", reason.rawValue)
        json.say("pull", pull)
        json.say("branch", branch)
        return json
    }
}

/// A touch is told again only after this long, so the last one can be up to this much later. In seconds.
private let touchAgain = 600

extension Session {
    /// Whether the session waits for a decision of mine (docs/milestones.md, "Depends on me, or
    /// not"). How its pull requests or branch stand never counts.
    public var dependsOnMe: Bool { !isLeftOut && ((isStuck && state != .ended) || status.kind == .needsYou) }

    /// It still waits, and does not count as one that needs me until it asks something new.
    public var isSetAside: Bool { status.kind == .setAside }

    /// The ID of its level, and "" for the default one, as a filter has it.
    public var level: String { attention?.level ?? "" }

    /// What it waits for counts nowhere, since I set it aside or since its level leaves it out.
    public var isLeftOut: Bool { isSetAside || attention.map { !$0.counts } ?? false }

    /// Its level keeps it out of the way: faded, after the others, and in a group of its own by status. One
    /// that counts again is among the others until I have answered.
    public var isApart: Bool { attention.map { $0.isDimmed && !$0.counts } ?? false }

    var isFavorite: Bool { switches.contains(AttentionChoices.favorite) }

    /// Whether it waits for something that needs me.
    public var canBeSetAside: Bool { !wait.isEmpty && dependsOnMe }

    /// Its status when the collector says none, or one that is not known here.
    var statusFromState: SessionStatus {
        switch state {
        case .needsInput, .error: SessionStatus(.needsYou)
        case .working, .background: SessionStatus(.working)
        case .finished, .idle: SessionStatus(.idle)
        case .ended: SessionStatus(.ended)
        case .unknown: SessionStatus()
        }
    }

    /// Whether the session works in that one of its repositories: since its last prompt, or else last of
    /// all, which is the first one.
    func isWorkedIn(_ repo: Int) -> Bool {
        if repo == 0 { return true }
        guard let lastPromptAt else { return false }
        return repos[repo].touchedAt.orOldest.adding(seconds: touchAgain) > lastPromptAt
    }

    /// Whether it edited a file or committed there since its last prompt. Never when that is not known.
    func isChangedIn(_ repo: Int) -> Bool {
        guard let lastPromptAt, let changedAt = repos[repo].changedAt else { return false }
        return changedAt.adding(seconds: touchAgain) > lastPromptAt
    }
}
