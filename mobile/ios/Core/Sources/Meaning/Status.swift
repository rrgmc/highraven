import Foundation

/// What a session is doing now, in the order in which the groups are shown: what needs me first.
public enum StatusKind: String, CaseIterable, Sendable {
    /// It asked something, and stopped for me.
    case needsYou = "needs_you"
    /// Its turn ended with an error.
    case failed
    /// A turn is running.
    case working
    /// Its turn ended, and its own tasks or subagents go on.
    case background
    /// Its turn ended, and it waits only for CI.
    case waiting
    /// Its turn ended, and it asked nothing.
    case finished
    /// Open, with no turn yet.
    case idle
    /// It needs me, and I said that I see to it later.
    case setAside = "set_aside"
    case ended
    case unknown

    /// Its place in that order.
    var rank: Int { Self.ranks[self, default: 0] }

    /// It asks something, or its turn failed.
    var needsMe: Bool { self == .needsYou || self == .failed }

    private static let ranks = Dictionary(uniqueKeysWithValues: allCases.enumerated().map { ($1, $0) })
}

/// Never how a pull request stands: that is `WorkStatus` (docs/protocol.md, "Status").
public struct SessionStatus: Hashable, Sendable {
    public var kind: StatusKind

    public init(_ kind: StatusKind = .unknown) { self.kind = kind }

    public init(json: JSONObject) { kind = json.named("kind") ?? .unknown }

    public var json: JSONObject { ["kind": .text(kind.rawValue)] }
}

/// A touch is told again only after this long, so the last one can be up to this much later. In seconds.
private let touchAgain = 600

extension Session {
    /// Whether the session waits for a decision of mine (docs/milestones.md, "Depends on me, or
    /// not"). How its pull requests or branch stand never counts.
    public var dependsOnMe: Bool { !isLeftOut && ((isStuck && state != .ended) || status.kind.needsMe) }

    /// What the badge beside a finished session says of its work: `readyToMerge` once it left it so, or
    /// how it landed: `merged`, with all its pull requests merged and none open, `tagPassed` or `pushed`. Nil for
    /// any other. It tells these from a session that finished only for now, as the status is "Finished" for all.
    public var workBadge: WorkKind? {
        guard status.kind == .finished, let work, work.isLeft else { return nil }
        return [.readyToMerge, .merged, .tagPassed, .pushed].contains(work.kind) ? work.kind : nil
    }

    /// It still waits, and does not count as one that needs me until it asks something new.
    public var isSetAside: Bool { status.kind == .setAside }

    /// The ID of its level, and "" for the default one, as a filter has it.
    public var level: String { attention?.level ?? "" }

    /// What it waits for counts nowhere, since I set it aside or since its level leaves it out.
    public var isLeftOut: Bool { isSetAside || attention.map { !$0.counts } ?? false }

    /// Its level keeps it out of the way: faded, after the others, and in a group of its own by status. One
    /// that counts again is among the others until I have answered.
    public var isApart: Bool { attention.map { $0.isDimmed && !$0.counts } ?? false }
    /// Its level puts it off, as On Hold and Muted do, and it asked nothing new that counts. A collector from
    /// before `held` says it only of those that are apart.
    public var isPutOff: Bool { attention.map { ($0.isHeld || $0.isDimmed) && !$0.counts } ?? false }

    var isFavorite: Bool { switches.contains(AttentionChoices.favorite) }

    /// Whether it waits for something that needs me.
    public var canBeSetAside: Bool { !wait.isEmpty && dependsOnMe }

    /// Its status when the collector says none, or one that is not known here.
    var statusFromState: SessionStatus {
        switch state {
        case .needsInput: SessionStatus(.needsYou)
        case .error: SessionStatus(.failed)
        case .working: SessionStatus(.working)
        case .background:
            SessionStatus(subagents == 0 && !background && !waitPr.isEmpty ? .waiting : .background)
        case .finished: SessionStatus(.finished)
        case .idle: SessionStatus(.idle)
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
