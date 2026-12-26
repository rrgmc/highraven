/// A notice as text, as the desktop has it (docs/collector.md, "Notifications"):
///
///     Needs input: Fix the tray icon
///     Should I merge it? (example/shop, laptop)
///
/// On Android it is in the package `notices`.
public enum NoticeText {
    /// Those with a heading.
    public static let kinds = [
        "needs_input", "may_need_input", "error", "stuck", "ci_failed", "pr_merged", "pr_blocked", "ready_to_merge",
        "all_merged", "not_landed", "turn_finished",
    ]

    /// Empty for a kind that this version does not know.
    public static func heading(kind: String) -> String {
        switch kind {
        case "needs_input": "Needs input"
        case "may_need_input": "May need input"
        case "error": "Error"
        case "stuck": "Possibly stuck"
        case "ci_failed": "CI failed"
        case "pr_merged": "Merged"
        case "pr_blocked": "PR blocked"
        case "ready_to_merge": "Ready to merge"
        case "all_merged": "All merged"
        case "not_landed": "Not landed"
        case "turn_finished": "Turn finished"
        default: ""
        }
    }

    /// Of a line among the notifications: there is always one.
    public static func state(kind: String) -> String {
        let heading = heading(kind: kind)
        return heading.isEmpty ? "Notified" : heading
    }

    public static func title(_ notice: Notice) -> String {
        [heading(kind: notice.kind), notice.title.isEmpty ? "a session" : notice.title]
            .filter { !$0.isEmpty }.joined(separator: ": ")
    }

    public static func body(_ notice: Notice) -> String {
        let place = [notice.project, notice.machine].filter { !$0.isEmpty }.joined(separator: ", ")
        let asked = Texts.asked(reason: notice.reason, question: notice.question)
        let about = asked.isEmpty ? Texts.reason(notice.status) : asked
        if about.isEmpty { return place }
        return place.isEmpty ? about : "\(about) (\(place))"
    }
}

/// Whether the notice is about its pull requests, and not about the session's own work.
public func isAboutPulls(_ kind: String) -> Bool {
    ["ci_failed", "pr_merged", "pr_blocked", "ready_to_merge", "all_merged", "not_landed"].contains(kind)
}

/// Whether two notices of one session are about the same matter, so that the newer one makes the other old.
func isSameMatter(_ kind: String, _ other: String) -> Bool {
    let questions = ["needs_input", "may_need_input"]
    return kind == other || questions.contains(kind) && questions.contains(other)
}

/// Whether what a notice told of is over, by what the collector says of its `session` now: nil for one that
/// is archived or gone. What only tells of something that happened is never over by itself.
public func isSettled(_ kind: String, _ session: Session?) -> Bool {
    guard let session else { return true }
    func isNoMore(_ what: StatusKind) -> Bool {
        switch session.status.kind {
        // A question comes before a pull request, which may be as it was behind it.
        case what, .needsYou, .setAside, .unknown: false
        default: session.statusAfterWork?.kind != what
        }
    }
    // I put off what it waits for, or its level leaves it out: it notifies again when it may need me for
    // something else.
    if session.isLeftOut && ["needs_input", "may_need_input", "error", "stuck"].contains(kind) { return true }
    return switch kind {
    case "needs_input", "may_need_input":
        session.state != .needsInput && !session.asksMeanwhile && !session.stillAsks
    case "error": session.state != .error
    case "stuck": !session.isStuck
    case "ci_failed", "pr_blocked": isNoMore(.pullBlocked)
    case "ready_to_merge": isNoMore(.readyToMerge)
    case "not_landed": isNoMore(.notLanded)
    default: false
    }
}
