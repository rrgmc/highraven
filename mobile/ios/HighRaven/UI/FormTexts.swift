import Meaning

// What the form of a view says. The names are those of the desktop, as on Android.

extension FilterPart {
    var title: String {
        switch self {
        case .status: "Status"
        case .place: "Project and machine"
        }
    }
}

extension FilterField {
    var title: String {
        switch self {
        case .active: "Right now"
        case .status: "Status"
        case .attention: "Attention"
        case .switches: "Marked as"
        case .category: "Category"
        case .project: "Project"
        case .machine: "Machine"
        case .account: "Account"
        case .agent: "Agent"
        }
    }

    /// One that only a newer version knows, or that nothing has any more, is written as it is.
    func text(of value: String, _ attention: AttentionChoices) -> String {
        let text =
            switch self {
            case .active: value == SessionFilter.activeNow ? "Active now" : value
            case .status: Texts.status(value: value)
            case .agent: Texts.agent(value)
            case .project: PillField.project.shortName(of: value)
            case .attention: Texts.level(attention, value)
            case .switches: Texts.switchName(attention, value)
            default: value
            }
        if !text.isEmpty { return text }
        return self == .category ? Texts.uncategorized : "No \(title.lowercased())"
    }
}

extension FilterField {
    /// The same for VoiceOver, with the whole name of a project: two can have the same short one.
    func spoken(of value: String, _ attention: AttentionChoices) -> String {
        self == .project && !value.isEmpty ? value : text(of: value, attention)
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
        case .status: "Status"
        case .attention: "Attention"
        case .agent: "Agent"
        }
    }

    /// Of what is chosen at a depth. Nil is where the groups end.
    static func text(_ level: GroupLevel?, at depth: Int) -> String {
        guard let level else { return depth == 0 ? "No groups" : "No subgroups" }
        return depth == 0 ? level.title : "then \(level.title)"
    }
}

// What a layout says. The words are those of the desktop's window Session Layouts.

extension SessionLook.Mark {
    var title: String {
        switch self {
        case .label: "Label"
        case .symbol: "Colored circle"
        }
    }
}

extension SessionLook.Title {
    var title: String {
        switch self {
        case .below: "On its own line"
        case .beside: "Beside the status"
        }
    }
}

extension SessionLook.ProjectPlace {
    var title: String {
        switch self {
        case .pills: "With the other pills"
        case .picture: "Also a picture at the left"
        case .afterTitle: "After the title"
        }
    }
}

extension SessionLook.Field {
    var title: String {
        switch self {
        case .name: "Name"
        case .icon: "Icon"
        case .hidden: "Hidden"
        }
    }
}

extension SessionLook.Progress {
    var title: String {
        switch self {
        case .line: "On a line of its own"
        case .numbers: "On its own line, without text"
        case .count: "Only the count"
        case .hidden: "Hidden"
        }
    }
}

extension SessionLook.BranchesShown {
    var title: String {
        switch self {
        case .oneLine: "One line"
        case .upTo1: "Up to 1"
        case .upTo2: "Up to 2"
        case .upTo3: "Up to 3"
        case .upTo5: "Up to 5"
        case .hidden: "Hidden"
        }
    }
}

extension SessionLook.Pulls {
    var title: String {
        switch self {
        case .all: "With their checks"
        case .checksUnlessPassed: "With checks unless all passed"
        case .problems: "Only with a problem"
        case .summary: "Summary in one line"
        case .hidden: "Hidden"
        }
    }
}

extension SessionLook.Context {
    var title: String {
        switch self {
        case .pie: "Always"
        case .from80: "Only from 80%"
        case .hidden: "Hidden"
        }
    }
}

extension RowsLook.HighlightShown {
    var title: String {
        switch self {
        case .off: "Off"
        case .fades: "For 15 seconds"
        case .stays: "Always"
        }
    }
}

extension RowsLook.Spacing {
    var title: String {
        switch self {
        case .tight: "Small"
        case .medium: "Medium"
        case .wide: "Large"
        }
    }
}

extension SessionLayout {
    /// What a built-in one is for. Nil for one of the user's own.
    var purpose: String? {
        if !isBuiltIn { return nil }
        return switch id {
        case SessionLayouts.full: "Everything"
        case "compact": "As many sessions as fit"
        case "calm": "What matters now"
        case "pull_requests": "How the branches stand"
        default: nil
        }
    }

    /// How many views look so. A change of it shows in all of them.
    func useText(_ uses: Int) -> String {
        if uses == 0 { return "No view uses this layout." }
        let text = "\(counted(uses, "view uses", "views use")) this layout."
        return uses == 1 ? text : text + " A change shows in all of them."
    }

    /// Of the question before it is deleted.
    func leavingText(_ uses: Int, isDefault: Bool) -> String {
        let always = "This cannot be undone."
        if isDefault {
            return uses == 0
                ? "It is the default, and Full takes its place. \(always)"
                : "It is the default, and Full takes its place, also in \(counted(uses, "view", "views")). \(always)"
        }
        return switch uses {
        case 0: "No view uses it. \(always)"
        case 1: "The view that uses it follows the default layout then. \(always)"
        default: "The \(uses) views that use it follow the default layout then. \(always)"
        }
    }
}

extension FinishedPlace {
    var title: String {
        switch self {
        case .byStatus: "By their status"
        case .first: "First"
        case .last: "Last"
        }
    }
}

extension SessionOrder {
    var title: String {
        switch self {
        case .status: "Status"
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
