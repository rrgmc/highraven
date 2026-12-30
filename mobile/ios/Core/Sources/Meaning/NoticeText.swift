import CryptoKit
import Foundation

/// What a notification says, as on the desktop (docs/design.md, "What a notification looks like"):
///
///     shop
///     Fix the tray icon
///     Should I merge it?
public struct NoticeLines: Hashable, Sendable {
    public var title: String
    /// Empty without a project.
    public var subtitle: String
    public var text: String
}

/// A notice as text. On Android it is in the package `notices`.
public enum NoticeText {
    /// Those with a heading.
    public static let kinds = [
        "needs_input", "may_need_input", "error", "stuck", "ci_failed", "pr_merged", "pr_blocked", "ready_to_merge",
        "all_merged", "tag_passed", "pushed", "not_landed", "turn_finished",
    ]

    /// Empty for a kind that this version does not know. `reason` is what the session waits for.
    public static func heading(kind: String, reason: String = "") -> String {
        switch kind {
        case "needs_input": reason == Needs.approvalReason ? "Needs approval" : "Needs input"
        case "may_need_input": "May need input"
        case "error": "Error"
        case "stuck": "Possibly stuck"
        case "ci_failed": "CI failed"
        case "pr_merged": "Merged"
        case "pr_blocked": "PR blocked"
        case "ready_to_merge": "Ready to merge"
        case "all_merged": "All merged"
        case "tag_passed": "Tag passed"
        case "pushed": "Pushed"
        case "not_landed": "Not landed"
        case "turn_finished": "Turn finished"
        default: ""
        }
    }

    /// Of a line among the notifications: there is always one.
    public static func state(kind: String, reason: String = "") -> String {
        let heading = heading(kind: kind, reason: reason)
        return heading.isEmpty ? "Notified" : heading
    }

    /// The project goes without its owner, and the computer is left out. `showsStatus` is whether a picture
    /// beside the text shows the status. Only then a question goes without its "Needs input".
    public static func lines(_ notice: Notice, showsStatus: Bool) -> NoticeLines {
        func joined(_ parts: String...) -> String { parts.filter { !$0.isEmpty }.joined(separator: ": ") }
        let heading = heading(kind: notice.kind, reason: notice.reason)
        let title = notice.title.isEmpty ? "a session" : notice.title
        let asked = Texts.asked(reason: notice.reason, question: notice.question)
        let about = asked.isEmpty ? Texts.reason(notice.status) : asked
        if notice.project.isEmpty { return NoticeLines(title: joined(heading, title), subtitle: "", text: about) }
        let isQuestion = notice.kind == "needs_input" && !about.isEmpty
        return NoticeLines(
            title: shortName(of: notice.project), subtitle: title,
            text: joined(isQuestion && showsStatus ? "" : heading, about))
    }

    /// "shop" of "example/shop".
    public static func shortName(of project: String) -> String {
        project.split(separator: "/").last.map(String.init) ?? project
    }
}

/// What the picture of a notification has for a project without an icon of its own.
public enum ProjectSign {
    /// "PA" of "example/personal-assistant", "SH" of "example/shop".
    public static func initials(of project: String) -> String {
        let words = NoticeText.shortName(of: project).unicodeScalars.split { !isPartOfWord($0) }
        func first(_ word: Substring.UnicodeScalarView, _ count: Int) -> String {
            String(String.UnicodeScalarView(word.prefix(count)))
        }
        guard let word = words.first else { return "?" }
        return (words.count > 1 ? first(word, 1) + first(words[1], 1) : first(word, 2)).uppercased()
    }

    private static func isPartOfWord(_ character: Unicode.Scalar) -> Bool {
        switch character.properties.generalCategory {
        case .uppercaseLetter, .lowercaseLetter, .titlecaseLetter, .modifierLetter, .otherLetter, .decimalNumber,
            .letterNumber, .otherNumber:
            true
        default: false
        }
    }

    // Dark enough for white letters. Never changed, and the same as on the desktop: a project keeps the one
    // that it has.
    private static let colors = [
        "#3730a3", "#0f766e", "#9d174d", "#1d4ed8", "#4d7c0f", "#6b21a8", "#9a3412", "#155e75", "#334155",
        "#166534", "#a21caf", "#713f12",
    ]

    /// Always the same for one name, on every device: "#6b21a8".
    public static func color(of project: String) -> String {
        let first = SHA256.hash(data: Data(project.lowercased().utf8)).first { _ in true } ?? 0
        return colors[Int(first) % colors.count]
    }
}

/// Whether the notice is about its pull requests, tags and pushes, and not about the session's own work.
public func isAboutPulls(_ kind: String) -> Bool {
    [
        "ci_failed", "pr_merged", "pr_blocked", "ready_to_merge", "all_merged", "tag_passed", "pushed", "not_landed",
    ].contains(kind)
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
    func isNoMore(_ what: WorkKind) -> Bool {
        switch session.state {
        // It says nothing of its work without a pull request while it asks something.
        case .needsInput, .error, .unknown: false
        default: session.work?.kind != what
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
