/// A notice as text, as the desktop has it (docs/collector.md, "Notifications"):
///
///     Needs input: Fix the tray icon
///     Should I merge it? (example/shop, laptop)
///
/// On Android it is in the package `notices`.
public enum NoticeText {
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
