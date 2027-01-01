import Foundation

/// All pull requests of a session in one line: `SessionLook.Pulls.summary`.
public struct PullsSummary: Hashable, Sendable {
    /// Of the open ones together, and of the tags and commits whose checks run or failed. Nil when none of
    /// them counts, as a skipped one does not.
    public var checks: Checks?
    /// Of the one that takes longest, of those that tell.
    public var secondsLeft: Int?
    /// Those of one state each: the open ones, the drafts, and those that no forge told of.
    public var live: [[PullStatus]]
    /// What the open ones and the drafts wait for: problems first, unless there is only one of them.
    public var waits: [PullWait]
    /// Those whose checks run or failed.
    public var tags: [TagStatus]
    /// The merged and the closed ones, as in `live`.
    public var over: [[PullStatus]]
}

public struct PullWait: Hashable, Sendable {
    public enum Kind: CaseIterable, Sendable {
        case conflict, checksFailed, changesRequested, approved, queue
    }

    public var kind: Kind
    /// How many of them do, or nil when only one is open.
    public var count: Int?
    /// Of that single one in the queue.
    public var place = 0
    /// Likewise: until it is merged.
    public var secondsLeft: Int?
}

/// A part of the line, the most important first. That is not the order in which they show.
public enum SummaryPart: String, CaseIterable, Sendable {
    case bar, percent, open, conflict
    case changesRequested = "changes_requested"
    case timeLeft = "left"
    /// The red in the bar says it too.
    case checksFailed = "failing"
    /// The drafts, and those that no forge told of.
    case otherLive = "other_live"
    case approved, queue, tag, over

    public init(_ wait: PullWait.Kind) {
        self =
            switch wait {
            case .conflict: .conflict
            case .checksFailed: .checksFailed
            case .changesRequested: .changesRequested
            case .approved: .approved
            case .queue: .queue
            }
    }

    /// Which of the parts, each with its width, show in the room. What is less important than the time left
    /// shows only when nothing was left out before it, or "1 approved" would hide that there is more.
    public static func fitting(_ parts: [(part: SummaryPart, width: Double)], gap: Double, room: Double) -> [Bool] {
        var fits = parts.map { _ in false }
        // Less than a point is a number that lost its end.
        var left = room + gap + 0.5
        var isWhole = true
        for part in allCases {
            for at in parts.indices where parts[at].part == part {
                let needed = parts[at].width + gap
                fits[at] = needed <= left && (isWhole || !part.isAfterTheTime)
                if fits[at] { left -= needed } else { isWhole = false }
            }
        }
        return fits
    }

    private var isAfterTheTime: Bool {
        switch self {
        case .bar, .percent, .open, .conflict, .changesRequested, .timeLeft: false
        case .checksFailed, .otherLive, .approved, .queue, .tag, .over: true
        }
    }
}

extension Session {
    /// For any look that has `SessionLook.Pulls.summary`. Nil when there is nothing to say.
    public func pullsSummary(now: Instant) -> PullsSummary? {
        let lines = activeRepoLines(now: now)
        let pulls = lines.flatMap(\.pulls)
        let tags = lines.flatMap { $0.status?.tags ?? [] }.filter(\.checks.isNews)
        let commits = lines.compactMap(\.ownCommit).filter(\.checks.isNews)
        if pulls.isEmpty && tags.isEmpty && commits.isEmpty { return nil }
        let open = pulls.filter(\.isOpen)
        let checks =
            open.map { ($0.checks, $0.polledAt) } + tags.map { ($0.checks, $0.polledAt) }
            + commits.map { ($0.checks, $0.polledAt) }
        func groups(_ states: [PullState]) -> [[PullStatus]] {
            states.map { state in pulls.filter { $0.shownState == state } }.filter { !$0.isEmpty }
        }
        return PullsSummary(
            checks: Checks(together: checks.compactMap(\.0)),
            secondsLeft: checks.compactMap { $0.0?.secondsLeft(polledAt: $0.1, now: now) }.max(),
            live: groups([.open, .draft, .unread]),
            waits: open.count == 1 ? open[0].waits(now: now) : open.waits, tags: tags, over: groups([.merged, .closed]))
    }
}

private enum PullState {
    case open, draft, unread, merged, closed
}

extension PullStatus {
    fileprivate var shownState: PullState {
        if isOpen { return isDraft ? .draft : .open }
        return state == "merged" ? .merged : state == "closed" ? .closed : .unread
    }

    /// The bar says it of failed checks.
    fileprivate func waits(now: Instant) -> [PullWait] {
        let kinds: [PullWait.Kind] = [.approved, .changesRequested, .conflict, .queue]
        return kinds.filter(waits(for:)).map {
            PullWait(kind: $0, count: nil, place: mergeQueue, secondsLeft: queueLeft(now: now))
        }
    }

    fileprivate func waits(for kind: PullWait.Kind) -> Bool {
        switch kind {
        case .conflict: mergeable == "conflicting"
        case .checksFailed: checks.hasFailed
        case .changesRequested: review == "changes_requested"
        case .approved: review == "approved"
        case .queue: mergeQueue > 0
        }
    }
}

extension [PullStatus] {
    fileprivate var waits: [PullWait] {
        PullWait.Kind.allCases.compactMap { kind in
            let count = count { $0.waits(for: kind) }
            return count > 0 ? PullWait(kind: kind, count: count) : nil
        }
    }
}

extension Checks {
    /// Of those that are done, passed or failed, so that it is 100 only when all are.
    public var percentDone: Int { (passed + failed) * 100 / max(1, counted) }

    fileprivate init?(together all: [Checks]) {
        self.init()
        for one in all {
            passed += one.passed
            failed += one.failed
            running += one.running
            queued += one.queued
        }
        if counted == 0 { return nil }
    }
}

extension Checks? {
    /// Those that all passed say nothing without a pull request.
    fileprivate var isNews: Bool { map { $0.isRunning || $0.failed > 0 } ?? false }
}
