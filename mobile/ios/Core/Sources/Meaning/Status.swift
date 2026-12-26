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

    /// Whether it needs me, and its collector knows how to set it aside.
    public var canBeSetAside: Bool { !wait.isEmpty && dependsOnMe }

    /// The status of a session whose collector says none, from its state and from what the forges say.
    /// Without the minute after the work and the second status, which only a collector knows.
    var statusFromState: SessionStatus {
        switch state {
        case .needsInput, .error: return SessionStatus(.needsYou)
        case .working: return SessionStatus(.working)
        case .unknown: return SessionStatus()
        case .background:
            // A wait on CI alone is nobody's work: the forge's.
            if subagents > 0 || background || waitPr.isEmpty { return SessionStatus(.working) }
            guard let work = statusOfWork else { return SessionStatus(.idle) }
            return work.kind == .pullBlocked ? SessionStatus(.waiting, .checks, pull: work.pull) : work
        case .ended: return statusOfWork ?? SessionStatus(.ended)
        case .finished, .idle: return statusOfWork ?? SessionStatus(.idle)
        }
    }

    /// What the forges say of a session that does nothing itself.
    private var statusOfWork: SessionStatus? {
        let pulls = forge.flatMap(\.pulls)
        // What is mine to do comes before what goes on by itself, and of two alike the first.
        let open = pulls.filter(\.isOpen).map(\.standing)
        let mine = [.pullBlocked, .readyToMerge, .yourTurn].lazy.compactMap { (kind: StatusKind) in
            open.first { $0.kind == kind }
        }
        let first = mine.first ?? open.first
        if !waitPr.isEmpty {
            // It armed the merge itself, and only a trouble can stop that.
            if let first, first.kind == .pullBlocked || first.kind == .waiting { return first }
            return SessionStatus(.waiting, .checks, pull: first?.pull ?? "")
        }
        if let status = first ?? notLanded { return status }
        guard let merged = pulls.first(where: { $0.state == "merged" }) else { return nil }
        let known = Set(pulls.map(\.url))
        let isAllKnown =
            pulls.allSatisfy { $0.state == "merged" || $0.state == "closed" }
            && self.pulls.allSatisfy { known.contains($0.url) }
        return isAllKnown ? SessionStatus(.merged, pull: merged.url) : nil
    }

    /// Work that no pull request has: on a branch of its own that the session worked in.
    private var notLanded: SessionStatus? {
        for (index, repo) in repos.enumerated() {
            // The forge speaks of a commit only when no pull request covers it.
            let known = forge.first { $0.dir == repo.dir && $0.repo == repo.repo }
            guard let commit = known?.commit, !commit.isOnDefaultBranch, commit.status != "no_access",
                !repo.branch.isEmpty,
                // A worktree is made for work. Any other checkout may only have been read.
                repo.isWorktree || isWorkedIn(index)
            else { continue }
            let isNotPushed = commit.status == "not_pushed"
            // A branch that was only made, such as by a worktree for a question, holds no work.
            if isNotPushed || repo.headSha != repo.firstSha {
                return SessionStatus(.notLanded, isNotPushed ? .notPushed : .noPull, branch: repo.branch)
            }
        }
        return nil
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

extension PullStatus {
    /// Where an open one stands.
    fileprivate var standing: SessionStatus {
        let (kind, reason) = kindAndReason
        return SessionStatus(kind, reason, pull: url)
    }

    private var kindAndReason: (StatusKind, StatusReason) {
        let checks = checks ?? Checks()
        // A queue takes only what can be merged, so a check that failed there was not required.
        if mergeQueue > 0 { return (.waiting, .queue) }
        if checks.failed > 0 { return (.pullBlocked, .checksFailed) }
        if mergeable == "conflicting" { return (.pullBlocked, .conflict) }
        if review == "changes_requested" { return (.pullBlocked, .changesRequested) }
        if checks.isRunning { return (.waiting, .checks) }
        if isDraft { return (.yourTurn, .draft) }
        if review == "review_required" { return (.waiting, .review) }
        // Right after a push there are none yet, so without any it is never called ready.
        if mayGetChecks { return (.waiting, .checks) }
        if checks.passed == 0 { return (.yourTurn, .open) }
        return mergeable == "mergeable" ? (.readyToMerge, .notSaid) : (.waiting, .forge)
    }
}
