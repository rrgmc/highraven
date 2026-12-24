import Meaning

// What the form of a view says. The names are those of the desktop, as on Android.

extension FilterPart {
    var title: String {
        switch self {
        case .state: "Agent and work"
        case .place: "Project and machine"
        }
    }
}

extension FilterField {
    var title: String {
        switch self {
        case .state: "Agent state"
        case .status: "Work status"
        case .category: "Category"
        case .project: "Project"
        case .machine: "Machine"
        case .account: "Account"
        case .agent: "Agent"
        }
    }

    /// One that only a newer version knows, or that nothing has any more, is written as it is.
    func text(of value: String) -> String {
        let text =
            switch self {
            case .state: SessionState(rawValue: value).map(Texts.state) ?? value
            case .status: StatusKind(rawValue: value).map(Texts.status) ?? value
            case .agent: Texts.agent(value)
            default: value
            }
        if !text.isEmpty { return text }
        return self == .category ? Texts.uncategorized : "No \(title.lowercased())"
    }
}

extension Choice {
    /// What VoiceOver says of a value.
    var spoken: String {
        switch self {
        case .any: "Not filtered"
        case .only: "Shown"
        case .not: "Left out"
        }
    }

    /// What a tap does.
    var hint: String {
        switch self {
        case .any: "Shows only these"
        case .only: "Leaves these out"
        case .not: "Filters by it no more"
        }
    }
}

extension GroupLevel {
    var title: String {
        switch self {
        case .category: "Category"
        case .project: "Project"
        case .machine: "Machine"
        case .account: "Account"
        case .status: "Work status"
        case .state: "Agent state"
        case .agent: "Agent"
        }
    }

    /// Of what is chosen at a depth. Nil is where the groups end.
    static func text(_ level: GroupLevel?, at depth: Int) -> String {
        guard let level else { return depth == 0 ? "No groups" : "No subgroups" }
        return depth == 0 ? level.title : "then \(level.title)"
    }
}

extension SessionOrder {
    var title: String {
        switch self {
        case .status: "Work status"
        case .finish: "Finishes soonest"
        case .lastActivity: "Last activity"
        case .start: "Start"
        case .title: "Title"
        }
    }

    func direction(reversed: Bool) -> String {
        self == .title ? reversed ? "Z to A" : "A to Z" : reversed ? "Oldest first" : "Newest first"
    }
}
