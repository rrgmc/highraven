import Foundation

/// How a session looks in a list: which parts it has, and how each one shows (docs/milestones.md, M24).
/// At first it is as in the built-in layout Full. How the rows themselves look is `RowsLook`.
///
/// The keys and values are those of the desktop (docs/design.md, "The file"). What this version does not
/// know, or does not offer, shows as in Full and is written back: the place of the pills, the working time and
/// a line for every branch are only the desktop's.
public struct SessionLook: Hashable, Sendable {
    public enum Mark: String, CaseIterable, Sendable {
        case label
        /// Only the colored shape.
        case symbol
    }

    public enum Title: String, CaseIterable, Sendable {
        /// On a line of its own, under the status.
        case below
        /// In the first line, after the status.
        case beside
    }

    public enum ProjectPlace: String, CaseIterable, Sendable {
        /// With the other pills.
        case pills
        /// There, and as a picture before all lines, also when its pill is hidden.
        case picture
        /// In place of its pill.
        case afterTitle = "after_title"
    }

    /// A pill of what the session belongs to. `Session.pills` says when it is left out.
    public enum Field: String, CaseIterable, Sendable {
        case name
        /// Without its name.
        case icon
        case hidden
    }

    public enum Progress: String, CaseIterable, Sendable {
        /// A line of its own: a bar with a piece for each step, and the step. The bar is whole where there are
        /// too many, or no count.
        case line
        /// The same line without the step: the bar, the count or the percentage, and the time left.
        case numbers
        /// "4/6"
        case count
        case hidden
    }

    public enum BranchesShown: String, CaseIterable, Sendable {
        /// One repository with one pull request, and "+2" for the others. The desktop does not know it.
        case oneLine = "one_line"
        // A line for each.
        case upTo1 = "up_to_1"
        case upTo2 = "up_to_2"
        case upTo3 = "up_to_3"
        case upTo5 = "up_to_5"
        case hidden
    }

    /// With tags, and with their checks. A problem is a conflict, a request for changes, or a failed check.
    public enum Pulls: String, CaseIterable, Sendable {
        case all
        case checksUnlessPassed = "checks_unless_passed"
        /// Only those with a problem. Their checks show unless all passed.
        case problems
        /// All of them on one line of their own (`Session.pullsSummary`), whatever the branches show.
        case summary
        case hidden
    }

    /// A small pie, and the percentage beside it.
    public enum Context: String, CaseIterable, Sendable {
        /// Always.
        case pie
        case from80 = "from_80"
        case hidden
    }

    /// The desktop can show both, and here that is a label.
    public var status = Mark.label
    /// Has an effect only with `Mark.symbol`: see `isTitleBeside`.
    public var title = Title.below
    public var project = Field.name
    public var account = Field.name
    public var agent = Field.hidden
    public var machine = Field.name
    public var projectPlace = ProjectPlace.pills
    public var progress = Progress.line
    /// The bars of the progress take what their line has left, all of a list as wide as each other.
    public var wideBars = false
    public var summary = true
    public var branches = BranchesShown.oneLine
    public var pulls = Pulls.all
    public var context = Context.pie
    public var lastActivity = true

    public init() {}

    public init(json stored: JSONObject) {
        let json = stored.withOneMark
        status = json.named("status") ?? status
        title = json.named("title") ?? title
        project = json.named("project") ?? project
        account = json.named("account") ?? account
        agent = json.named("agent") ?? agent
        machine = json.named("machine") ?? machine
        projectPlace = json.named("project_place") ?? projectPlace
        progress = json.named("progress") ?? progress
        wideBars = json.flagOrNil("wide_bars") ?? wideBars
        summary = json.flagOrNil("summary") ?? summary
        branches = json.named("branches") ?? branches
        pulls = json.named("pulls") ?? pulls
        context = json.named("context") ?? context
        lastActivity = json.flagOrNil("last_activity") ?? lastActivity
    }

    /// Every choice.
    public var json: JSONObject {
        [
            "status": .text(status.rawValue), "title": .text(title.rawValue), "project": .text(project.rawValue),
            "account": .text(account.rawValue), "agent": .text(agent.rawValue), "machine": .text(machine.rawValue),
            "project_place": .text(projectPlace.rawValue),
            "progress": .text(progress.rawValue), "wide_bars": .bool(wideBars), "summary": .bool(summary),
            "branches": .text(branches.rawValue), "pulls": .text(pulls.rawValue), "context": .text(context.rawValue),
            "last_activity": .bool(lastActivity),
        ]
    }

    /// Over what was read. A choice that is still the same stays as it was written there.
    public func json(over stored: JSONObject) -> JSONObject {
        json.over(stored.withOneMark, readAs: SessionLook(json: stored).json)
    }

    /// Whether the title is in the first line. A label leaves too little room for it there.
    public var isTitleBeside: Bool { title == .beside && status == .symbol }

    /// Without one, there are no bars.
    public var hasProgressLine: Bool { progress == .line || progress == .numbers }

    /// What the line of progress of a session says. Nil when it has none.
    public func progressLine(of session: Session, now: Instant) -> ShownProgress? {
        guard hasProgressLine else { return nil }
        let shown = session.shownProgress(now: now)
        if progress == .line { return shown }
        // Without its step, one that has no number would say nothing of how far it is. One that stopped before its
        // list was done has a gray bar, as in the desktop's first line.
        return shown?.hasNumbers == true ? shown : session.stoppedProgress(now: now)
    }

    /// Whether a session's summary shows below this line of progress. The step of its list says more than what it
    /// had done, where the line has it.
    public func showsSummary(below line: ShownProgress?) -> Bool {
        summary && !(progress == .line && line?.hasTasks == true)
    }

    /// How many branches have a line of their own, or nil when they have none.
    public var mostBranches: Int? {
        switch branches {
        case .upTo1: 1
        case .upTo2: 2
        case .upTo3: 3
        case .upTo5: 5
        case .oneLine, .hidden: nil
        }
    }

    /// Of one of the `GroupLevel.pills`. The other levels have no pill.
    public func field(at level: GroupLevel) -> Field {
        switch level {
        case .project: project
        case .account: account
        case .agent: agent
        case .machine: machine
        case .category, .status, .attention: .hidden
        }
    }

    /// Those of the pull requests, tags and commits that show with their branch, or alone.
    public func shows(_ checks: Checks?) -> Bool {
        guard let checks else { return false }
        return switch pulls {
        case .all: true
        case .checksUnlessPassed, .problems: checks.isRunning || checks.failed > 0
        case .summary, .hidden: false
        }
    }
}

extension JSONObject {
    /// Choices over the `stored` ones. One that is still as it was read from there stays as it was written, so that
    /// what only a newer version knows is kept.
    func over(_ stored: JSONObject, readAs before: JSONObject) -> JSONObject {
        stored.merging(filter { stored[$0.key] == nil || before[$0.key] != $0.value }) { $1 }
    }
}
