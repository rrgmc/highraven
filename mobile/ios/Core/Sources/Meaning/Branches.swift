import Foundation

/// The branches of a session that have a line each, and how many others there are.
public struct Branches: Hashable, Sendable {
    /// With only the pull requests, tags and commits that show.
    public var lines: [RepoLine]
    public var more: Int
    /// How many of those have a problem.
    public var problems: Int
}

extension Session {
    /// For a look that gives each branch a line, up to a number of them; else nil. Those with a problem come
    /// first, and so do the pull requests with one within a line (`RepoLine.items`). Which checks show is
    /// `SessionLook.shows`.
    public func branches(_ look: SessionLook, now: Instant) -> Branches? {
        guard let most = look.mostBranches else { return nil }
        let lines = lines(for: look.pulls, now: now).sorted(first: \.hasProblem)
        let rest = lines.dropFirst(most)
        return Branches(
            lines: lines.prefix(most).map { $0.showing(look.pulls) }, more: rest.count,
            problems: rest.count(where: \.hasProblem))
    }

    /// For a look that has one line for all branches, or only for the pull requests; else nil. Nil too when
    /// nothing of it is left.
    public func repoBrief(_ look: SessionLook, now: Instant) -> RepoBrief? {
        guard look.mostBranches == nil else { return nil }
        let hasRepositories = look.repositories == .oneLine
        guard look.pulls == .problems else {
            return repoBrief(repositories: hasRepositories, pulls: look.pulls == .all, now: now)
        }
        let lines = lines(for: look.pulls, now: now)
        let found =
            lines.first { $0.pulls.contains(where: \.isProblem) } ?? lines.first(where: \.hasProblem)
            ?? (hasRepositories ? lines.first : nil)
        guard let line = found?.showing(look.pulls) else { return nil }
        let count = lines.reduce(0) { $0 + $1.pulls.count(where: \.isProblem) }
        return RepoBrief(line: line, pull: line.pulls.first, others: max(0, count - 1))
    }

    /// Those that the session is busy with, and the others only for what shows of them.
    private func lines(for pulls: SessionLook.Pulls, now: Instant) -> [RepoLine] {
        switch pulls {
        case .all: activeRepoLines(now: now)
        case .problems: repoLines.filter { !$0.isFaded || $0.hasProblem }
        case .hidden: repoLines.filter { !$0.isFaded }
        }
    }
}

extension RepoLine {
    /// One of its pull requests has a problem, or a check of its branch or of a tag failed.
    fileprivate var hasProblem: Bool {
        pulls.contains(where: \.isProblem) || status?.commit?.isProblem == true
            || status?.tags.contains(where: \.isProblem) == true
    }

    fileprivate func showing(_ shown: SessionLook.Pulls) -> RepoLine {
        var line = self
        // A tag that names the commit has the same checks.
        if let sha = status?.commit?.sha, status?.tags.contains(where: { $0.sha == sha }) == true {
            line.status?.commit = nil
        }
        switch shown {
        case .all:
            break
        case .problems:
            line.pulls.removeAll { !$0.isProblem }
            line.status?.tags.removeAll { !$0.isProblem }
            if line.status?.commit?.isProblem == false { line.status?.commit = nil }
        case .hidden:
            line.pulls = []
            line.status?.tags = []
            line.status?.commit = nil
        }
        return line
    }
}

/// What the forges say of a line. A commit has only its checks.
public enum ForgeItem: Hashable, Sendable {
    case pull(PullStatus)
    case tag(TagStatus)
    case commit(CommitStatus)

    fileprivate var isRunning: Bool {
        switch self {
        case .pull(let pull): pull.isOpen && pull.checks?.isRunning == true
        case .tag(let tag): tag.checks?.isRunning == true
        case .commit(let commit): commit.checks?.isRunning == true
        }
    }

    fileprivate var isPullWithProblem: Bool {
        if case .pull(let pull) = self { pull.isProblem } else { false }
    }
}

extension RepoLine {
    /// In the order they show: those whose checks run, then the pull requests, the tags and the commit. In a
    /// list, which has a look, the pull requests with a problem are before all of them, and what runs keeps
    /// its place when checks are hidden.
    public func items(_ look: SessionLook? = nil) -> [ForgeItem] {
        let tags = status?.tags ?? []
        // A tag that names the commit has the same checks.
        let commit = status?.commit.flatMap { commit in tags.contains { $0.sha == commit.sha } ? nil : commit }
        var items = pulls.map(ForgeItem.pull) + tags.map(ForgeItem.tag)
        if let commit { items.append(.commit(commit)) }
        if look?.checks != .hidden { items = items.sorted(first: \.isRunning) }
        return look == nil ? items : items.sorted(first: \.isPullWithProblem)
    }
}

extension Array {
    /// Those that are so before the others, each in the order that they have.
    fileprivate func sorted(first isFirst: (Element) -> Bool) -> [Element] {
        filter(isFirst) + filter { !isFirst($0) }
    }
}

extension PullStatus {
    /// What hinders an open one.
    public enum Problem: Hashable, Sendable {
        case conflict, changesRequested, checksFailed
    }

    /// The first of them. A failed check comes last, as the checks beside it say it too.
    public var problem: Problem? {
        if !isOpen { return nil }
        if mergeable == "conflicting" { return .conflict }
        if review == "changes_requested" { return .changesRequested }
        return checks.hasFailed ? .checksFailed : nil
    }

    fileprivate var isProblem: Bool { problem != nil }
}

extension CommitStatus {
    /// Not on the default branch, whose failure is no session's.
    fileprivate var isProblem: Bool { !isOnDefaultBranch && checks.hasFailed }
}

extension TagStatus {
    fileprivate var isProblem: Bool { checks.hasFailed }
}

extension Checks? {
    fileprivate var hasFailed: Bool { map { $0.failed > 0 } ?? false }
}
