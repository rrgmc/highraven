import Foundation

/// What the place Now shows, from the top (docs/mobile.md, "Now"). Each session that is not archived
/// is in one of them, but for those that are over, merged or ended.
///
/// `tests/cases/mobile/now.json` has its rules: only the phone apps have this order.
public struct NowList: Hashable, Sendable {
    /// The cards: exactly the sessions that the collector counts for its tray.
    public var dependOnMe: [Session]
    /// At work first, then what waits for a merge queue, checks or a review.
    public var working: [Session]
    /// Stopped, with a pull request that is blocked or ready to merge, or work that has none.
    public var toFinish: [Session]
    /// Also one with a draft or a pull request without checks, or of which nothing is known yet.
    public var idle: [Session]

    public init(_ sessions: some Collection<Session>) {
        let shown = sessions.filter { !$0.isArchived }
        let others = shown.filter { !$0.dependsOnMe }
        dependOnMe = shown.filter(\.dependsOnMe).longestFirst(by: \.cardRank)
        working = others.filter { $0.status.kind == .working || $0.status.kind == .waiting }
            .longestFirst { $0.status.kind == .waiting ? 1 : 0 }
        toFinish = others.filter { $0.finishRank != nil }.longestFirst { $0.finishRank ?? 0 }
        idle = others.filter { [.idle, .yourTurn, .unknown].contains($0.status.kind) }
            .sorted { ($1.stateSince.orOldest, $0.id) < ($0.stateSince.orOldest, $1.id) }
    }
}

extension Session {
    /// Since when it is as it shows on Now. A state is as old as its last change, but one that is
    /// possibly stuck was at work until it was last heard of.
    public var waitsSince: Instant? {
        isStuck && status.kind != .needsYou ? lastEventAt ?? stateSince : stateSince
    }

    fileprivate var cardRank: Int {
        // It asks something that is certain, or its turn failed.
        if status.kind == .needsYou && !mayNeedInput { return 0 }
        return isStuck ? 1 : 2
    }

    /// Nil for one with nothing left to finish.
    fileprivate var finishRank: Int? {
        switch status.kind {
        case .pullBlocked: 0
        case .readyToMerge: 1
        case .notLanded: 2
        default: nil
        }
    }
}

extension [Session] {
    /// One whose time is not known goes last of its rank.
    fileprivate func longestFirst(by rank: (Session) -> Int) -> [Session] {
        let keys = map { (rank($0), $0.waitsSince?.milliseconds ?? .max, $0.id) }
        return indices.sorted { keys[$0] < keys[$1] }.map { self[$0] }
    }
}
