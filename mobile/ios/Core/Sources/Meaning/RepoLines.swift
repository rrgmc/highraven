import Foundation

/// One of a session's repositories with what the forges say of it, or the pull requests of one that
/// it does not work in. The same lines as in a row of the desktop.
public struct RepoLine: Hashable, Sendable {
    /// "shop"
    public var name: String
    /// "github.com/example/shop"; can be empty
    public var repo: String
    /// Within the session's folder; empty for the folder itself, or when it does not work there.
    public var dir = ""
    /// Or the commit, for a detached head.
    public var branch = ""
    public var pulls: [PullStatus] = []
    public var status: RepoStatus?
    /// The session works in it.
    public var isActive = false
    /// When the session last edited or committed there.
    public var changedAt: Instant?
    /// The session does not work in it, or only looks at it while it changes another.
    public var isFaded = false

    public init(name: String, repo: String) {
        self.name = name
        self.repo = repo
    }

    /// One that is not merged or closed, or a tag whose checks run: a release that goes on.
    fileprivate var isLive: Bool {
        pulls.contains { $0.state != "merged" && $0.state != "closed" } || hasRunningTag
    }

    /// What matters most is first: where checks run, then where the session works, then an open pull
    /// request.
    fileprivate var rank: Int {
        if hasRunningChecks { return 0 }
        if isActive { return 1 }
        return pulls.contains(where: \.isOpen) ? 2 : 3
    }

    private var hasRunningChecks: Bool {
        pulls.contains { $0.isOpen && $0.checks?.isRunning == true }
            || status?.commit?.checks?.isRunning == true || hasRunningTag
    }

    private var hasRunningTag: Bool { status?.tags.contains { $0.checks?.isRunning == true } == true }
}

/// What a row has room for: one repository's first pull request, and how many others there are.
public struct RepoBrief: Hashable, Sendable {
    public var line: RepoLine
    public var pull: PullStatus?
    public var others: Int

    public init(line: RepoLine, pull: PullStatus? = nil, others: Int = 0) {
        self.line = line
        self.pull = pull
        self.others = others
    }
}

extension Session {
    /// Every one, the most important first (`RepoLine.rank`). Those of one rank go by when the session last
    /// changed them, then by when it last looked. Without the forges, a pull request that the session
    /// linked is known by its number only.
    public var repoLines: [RepoLine] {
        var placed: Set<Int> = []
        let active = repos.indices.filter { isWorkedIn($0) && !isStartingPoint($0) }
        let changesOne = active.contains(where: isChangedIn)
        var lines = repos.enumerated().map { index, repo in
            let at = forge.firstIndex { $0.dir == repo.dir && $0.repo == repo.repo }
            if let at { placed.insert(at) }
            let name = !repo.repo.isEmpty ? repo.repo : repo.dir != "." ? repo.dir : project
            var line = RepoLine(name: lastPart(of: name), repo: repo.repo)
            line.dir = repo.dir == "." ? "" : repo.dir
            line.branch = repo.branch.isEmpty ? String(repo.headSha.prefix(7)) : repo.branch
            line.status = at.map { forge[$0] }
            line.pulls = line.status?.pulls ?? []
            line.isActive = active.contains(index)
            line.changedAt = repo.changedAt
            line.isFaded = !line.isActive || (changesOne && !isChangedIn(index))
            return line
        }
        for (index, status) in forge.enumerated() where !placed.contains(index) {
            var line = RepoLine(name: lastPart(of: status.repo), repo: status.repo)
            line.pulls = status.pulls
            line.status = status
            line.isFaded = true
            lines.append(line)
        }
        var shown = Set(lines.flatMap { $0.pulls.map(\.url) })
        for link in pulls where shown.insert(link.url).inserted {
            let name = lastPart(of: link.repo)
            let known = lines.firstIndex { $0.repo == link.repo } ?? lines.firstIndex { $0.name == name }
            if known == nil {
                var line = RepoLine(name: name, repo: link.repo)
                line.isFaded = true
                lines.append(line)
            }
            var pull = PullStatus()
            pull.url = link.url
            pull.number = link.number
            lines[known ?? lines.count - 1].pulls.append(pull)
        }
        // The place decides between equals: a sort need not keep their order.
        return lines.enumerated().sorted { one, other in
            if one.element.rank != other.element.rank { return one.element.rank < other.element.rank }
            let (changed, otherChanged) = (one.element.changedAt.orOldest, other.element.changedAt.orOldest)
            return changed != otherChanged ? changed > otherChanged : one.offset < other.offset
        }.map(\.element)
    }

    /// Those that the session is busy with now, and those with a pull request that is not over. Without the
    /// pull requests that are old news, or a session that goes on for weeks fills its row with them.
    public func activeRepoLines(now: Instant) -> [RepoLine] {
        repoLines.map { line in
            var line = line
            line.pulls.removeAll { isOldNews($0, now: now) }
            return line
        }.filter { !$0.isFaded || $0.isLive }
    }

    /// Whether a row leaves it out: over for a day since the session last linked it, or for three days when
    /// no forge told of it, as it can be open. An open one never is, nor one whose link has no time.
    private func isOldNews(_ pull: PullStatus, now: Instant) -> Bool {
        guard !pull.isOpen, let linkedAt = pulls.first(where: { $0.url == pull.url })?.linkedAt else { return false }
        let isOver = pull.state == "merged" || pull.state == "closed"
        return linkedAt.seconds(to: now) >= (isOver ? 1 : 3) * 24 * 60 * 60
    }

    /// Of the most important repository that has a pull request, else of the most important one.
    public func repoBrief(now: Instant) -> RepoBrief? {
        let lines = activeRepoLines(now: now)
        guard let line = lines.first(where: { !$0.pulls.isEmpty }) ?? lines.first else { return nil }
        let count = lines.reduce(0) { $0 + $1.pulls.count }
        return RepoBrief(line: line, pull: line.pulls.first, others: max(0, count - 1))
    }

    /// With only the pull requests and checks, or only the repositories, as the layout says. Nil when nothing
    /// of it is left: a branch whose checks all passed is no news without its name.
    public func repoBrief(repositories: Bool, pulls: Bool, now: Instant) -> RepoBrief? {
        if repositories && pulls { return repoBrief(now: now) }
        if repositories { return repoLines.first { !$0.isFaded }.map { RepoBrief(line: $0) } }
        guard pulls else { return nil }
        if let brief = repoBrief(now: now), brief.pull != nil { return brief }
        return activeRepoLines(now: now).first { line in
            line.status?.commit?.checks.map { $0.isRunning || $0.failed > 0 } == true
        }.map { RepoBrief(line: $0) }
    }

    /// The main checkout, while the session works in a worktree of the same repository: it is only where
    /// the work starts from.
    private func isStartingPoint(_ index: Int) -> Bool {
        let repo = repos[index]
        return !repo.isWorktree && !repo.repo.isEmpty
            && repos.indices.contains { repos[$0].isWorktree && repos[$0].repo == repo.repo && isWorkedIn($0) }
    }
}

/// While checks run or a merge queue does, a poll comes every minute (docs/collector.md, "What is polled").
private let nextPollWithin = 120

extension PullStatus {
    /// How many seconds it still takes in the merge queue. Nil when it is not known, or when no poll came since it
    /// should have been merged.
    public func queueLeft(now: Instant) -> Int? {
        guard isOpen, mergeQueue > 0, mergeQueueSeconds > 0 else { return nil }
        let left = mergeQueueSeconds - (polledAt?.seconds(to: now) ?? 0)
        return left > -nextPollWithin ? max(1, left) : nil
    }
}

extension Checks {
    /// The seconds until the checks end, as far as they were known at `polledAt`. From 0 down when they
    /// are overdue, by so much, or 0 when nobody knows by how much. Only a poll can tell that they are: until the next
    /// one they are in their last second. Nil when they do not tell, or when
    /// no poll came since they should have ended.
    public func secondsLeft(polledAt: Instant?, now: Instant) -> Int? {
        guard running + queued > 0 else { return nil }
        let since = polledAt?.seconds(to: now) ?? 0
        if isOverdue { return overdueSeconds > 0 ? min(0, -overdueSeconds - since) : 0 }
        guard let etaSeconds else { return nil }
        let left = etaSeconds - since
        return left > -nextPollWithin ? max(1, left) : nil
    }
}
