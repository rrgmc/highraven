import Foundation

/// How a session looks in a list: which parts it has, and how each one shows (docs/milestones.md, M24).
/// At first it is as in the built-in layout Full.
///
/// The keys and values are those of the desktop (docs/design.md, "The file"). What this version does not
/// know, or does not offer, shows as in Full and is written back: the places of the title and of the state,
/// the working time, the bar of the context and the place of the pills are only the desktop's.
public struct SessionLook: Hashable, Sendable {
    public enum Mark: String, CaseIterable, Sendable {
        case label
        /// Only the colored shape.
        case symbol
        case hidden
    }

    /// A pill of what the session belongs to.
    public enum Field: String, CaseIterable, Sendable {
        case always
        /// The account: and only when the collector has several.
        case unlessGrouped = "unless_grouped"
        /// Without its name, and unless the list is grouped by it.
        case icon
        case hidden
    }

    public enum Progress: String, CaseIterable, Sendable {
        /// A bar with a piece for each step, and the step. Whole where there are too many, or no count.
        case segments
        /// A whole bar with the percentage, and the step.
        case bar
        /// "4/6"
        case count
        case hidden

        /// The step has a line of its own.
        public var hasLine: Bool { self == .segments || self == .bar }
    }

    public enum Repositories: String, CaseIterable, Sendable {
        /// One repository with one pull request, and "+2" for the others. The desktop does not know it.
        case oneLine = "one_line"
        case atMost = "at_most"
        case hidden
        /// Not offered here, as one session could fill the screen: see `mostBranches`.
        case all
    }

    /// A problem is a conflict, a request for changes, or a failed check.
    public enum Pulls: String, CaseIterable, Sendable {
        case all, problems, hidden
    }

    public enum ChecksShown: String, CaseIterable, Sendable {
        case always
        case unlessPassed = "unless_passed"
        case hidden
    }

    public enum Context: String, CaseIterable, Sendable {
        /// A small one, and the percentage beside it.
        case pie
        case number
        /// The number, from 80%.
        case from80 = "from_80"
        case hidden
    }

    public enum Spacing: String, CaseIterable, Sendable {
        case tight, medium, wide
    }

    /// The most branches with a line that a layout offers here.
    public static let mostOffered = 5
    /// The same on the desktop, whose number is kept.
    private static let mostOnDesktop = 20

    public var state = Mark.label
    public var status = Mark.label
    public var project = Field.unlessGrouped
    public var account = Field.unlessGrouped
    public var agent = Field.hidden
    public var machine = Field.unlessGrouped
    public var progress = Progress.segments
    public var summary = true
    public var repositories = Repositories.oneLine
    /// Of `atMost`. The desktop has up to 20: see `mostBranches`.
    public var mostRepositories = 3
    public var pulls = Pulls.all
    /// Of the pull requests and branches that show.
    public var checks = ChecksShown.always
    public var context = Context.pie
    public var lastActivity = true
    public var spacing = Spacing.tight
    /// The session of each group that was active last.
    public var highlightsLatest = false
    /// Some seconds after its last activity: see `Highlight`.
    public var highlightFades = true
    /// Every other row a little darker.
    public var stripes = false

    public init() {}

    public init(json: JSONObject) {
        state = json.named("state") ?? state
        status = json.named("status") ?? status
        project = json.named("project") ?? project
        account = json.named("account") ?? account
        agent = json.named("agent") ?? agent
        machine = json.named("machine") ?? machine
        progress = json.named("progress") ?? progress
        summary = json.flagOrNil("summary") ?? summary
        repositories = json.named("repositories") ?? repositories
        if let most = json.integerOrNil("most_repositories"), (1...Self.mostOnDesktop).contains(most) {
            mostRepositories = most
        }
        pulls = json.named("pulls") ?? pulls
        checks = json.named("checks") ?? checks
        context = json.named("context") ?? context
        lastActivity = json.flagOrNil("last_activity") ?? lastActivity
        spacing = json.named("spacing") ?? spacing
        highlightsLatest = json.flagOrNil("highlight_latest") ?? highlightsLatest
        highlightFades = json.flagOrNil("highlight_fades") ?? highlightFades
        stripes = json.flagOrNil("stripes") ?? stripes
    }

    /// Every choice.
    public var json: JSONObject {
        [
            "state": .text(state.rawValue), "status": .text(status.rawValue), "project": .text(project.rawValue),
            "account": .text(account.rawValue), "agent": .text(agent.rawValue), "machine": .text(machine.rawValue),
            "progress": .text(progress.rawValue), "summary": .bool(summary),
            "repositories": .text(repositories.rawValue), "most_repositories": .integer(mostRepositories),
            "pulls": .text(pulls.rawValue), "checks": .text(checks.rawValue), "context": .text(context.rawValue),
            "last_activity": .bool(lastActivity), "spacing": .text(spacing.rawValue),
            "highlight_latest": .bool(highlightsLatest), "highlight_fades": .bool(highlightFades),
            "stripes": .bool(stripes),
        ]
    }

    /// Over what was read. A choice that is still the same stays as it was written there.
    public func json(over stored: JSONObject) -> JSONObject {
        let before = SessionLook(json: stored).json
        return stored.merging(json.filter { stored[$0.key] == nil || before[$0.key] != $0.value }) { $1 }
    }

    /// How many branches have a line of their own, or nil when they have none. Never more than are offered
    /// here.
    public var mostBranches: Int? {
        switch repositories {
        case .atMost: min(mostRepositories, Self.mostOffered)
        case .all: Self.mostOffered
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
        case .category, .status, .state, .attention: .hidden
        }
    }

    public func shows(_ checks: Checks?) -> Bool {
        guard let checks else { return false }
        return switch self.checks {
        case .always: true
        case .unlessPassed: checks.isRunning || checks.failed > 0
        case .hidden: false
        }
    }
}
