import Meaning
import SwiftUI

// The sentences about a session that more than one screen has. The short texts are in `Texts`. They are
// those of the Android app.

func counted(_ count: Int, _ one: String, _ several: String) -> String { "\(count) \(count == 1 ? one : several)" }

/// What is not empty, with a point between.
func joined(_ parts: String?..., by separator: String = " · ") -> String {
    parts.compactMap { $0 }.filter { !$0.isEmpty }.joined(separator: separator)
}

extension String {
    var nonEmpty: String? { isEmpty ? nil : self }
}

extension Session {
    var shownTitle: String { title.isEmpty ? "(no title)" : title }

    /// What its agent calls a session that I renamed.
    var shownOriginalTitle: String { originalTitle.isEmpty ? "(no title)" : originalTitle }

    /// What the pencil says. Nil for one that I did not rename.
    var renamedText: String? {
        guard isRenamed else { return nil }
        return originalTitle.isEmpty ? "Renamed, had no title" : "Renamed, was “\(originalTitle)”"
    }

    /// "Client work (the project's default)"
    var categoryText: String {
        if category.id == 0 { return Texts.uncategorized }
        return category.source == .project ? "\(category.name) (the project’s default)" : category.name
    }

    var hasQuestion: Bool {
        guard state == .needsInput || asksMeanwhile, let needs else { return false }
        return !needs.message.isEmpty || needs.isPlan
    }

    /// Why it failed and what it asks have the place of the line of its progress.
    func hasRoomForProgress(_ moment: Moment) -> Bool { !hasQuestion && failureText(moment) == nil }

    /// Why its last turn failed: "5-hour limit, resets at 07:00". Nil when it did not, or when that is not
    /// known.
    func failureText(_ moment: Moment) -> String? {
        Texts.failure(self, now: moment.now, in: moment.zone).nonEmpty
    }

    /// What it asks of me, or why it stopped. Nil when it asks nothing.
    func askText(_ moment: Moment) -> String? {
        if state == .error { return failureText(moment) ?? "Its last turn failed." }
        guard state == .needsInput || asksMeanwhile else { return nil }
        guard let needs else { return "It does not say for what." }
        if !needs.message.isEmpty {
            return needs.questions > 1 ? "\(needs.message) (1 of \(needs.questions))" : needs.message
        }
        if needs.isPlan { return "Plan to approve" }
        if needs.tool.isEmpty { return "It does not say for what." }
        return mayNeedInput ? "It may wait for a yes to use \(needs.tool)." : "It wants to use \(needs.tool)."
    }

    /// The names of the answers that its question offers.
    var answers: [String] { state == .needsInput || asksMeanwhile ? needs?.options ?? [] : [] }

    func stuckText(_ moment: Moment) -> String {
        lastEventAt.map { "Nothing has come from it since \(moment.text($0))." }
            ?? "Nothing has come from it for a while."
    }

    /// What goes on without it. Nil in another state.
    var backgroundText: String? {
        state == .background
            ? Texts.background(subagents: subagents, waitPr: waitPr, background: background).nonEmpty : nil
    }

    /// "Tasks: 2 of 4 done", with a word when the list may be out of date.
    var tasksTitle: String {
        "Tasks: \(tasks.completed) of \(tasks.count) done" + (tasksMayBeOutOfDate ? ", out of date?" : "")
    }

    /// When the agent last changed its list, and last sent it again as it was.
    func tasksAgeText(_ moment: Moment) -> String? {
        guard let tasksAt else { return nil }
        if moment.isJustNow(tasksAt) { return "Updated just now." }
        let updated = moment.age(tasksAt)
        guard let tasksConfirmedAt else { return "Updated \(updated) ago." }
        if moment.isJustNow(tasksConfirmedAt) { return "Updated \(updated) ago, confirmed just now." }
        let confirmed = moment.age(tasksConfirmedAt)
        return confirmed == updated ? "Updated \(updated) ago." : "Updated \(updated) ago, confirmed \(confirmed) ago."
    }

    /// How old its report is, and how far it can be trusted.
    func reportText(_ moment: Moment) -> String {
        joined(
            progressAt.map { moment.isJustNow($0) ? "Reported just now." : "Reported \(moment.age($0)) ago." },
            progress?.isGuess == true ? "The percentage is its own guess." : nil,
            reportsAnotherCount ? progress.map { "It counted \($0.done) of \($0.total) done." } : nil,
            wasAskedSinceReport ? "It was asked something else since." : nil,
            progressSchedule(now: moment.now).map { scheduleText($0, "report", moment) }, by: " ")
    }

    /// When its next summary comes, and when they end. Nil when they come only when it is asked.
    func nextSummaryText(_ moment: Moment) -> String? {
        summarySchedule(now: moment.now).map { scheduleText($0, "summary", moment) }
    }

    /// "The next report is due in ~5 min. The reports end at 16:40."
    private func scheduleText(_ schedule: ReportSchedule, _ what: String, _ moment: Moment) -> String {
        let next = schedule.due.map { due in
            let left = moment.now.seconds(to: due)
            return left > 0 ? "The next \(what) is due in \(Texts.checksLeft(seconds: left))." : "The next \(what) is due."
        }
        let several = what == "summary" ? "summaries" : "reports"
        return joined(next, schedule.ends.map { "The \(several) end at \(moment.text($0))." }, by: " ")
    }

    /// Why it is only taken to wait for me.
    func guessText(_ moment: Moment) -> String {
        guard let event = stateEventAt, let since = stateSince else { return "This is a guess." }
        // The names are the agent's own, so they stand as they are.
        let what = joined(stateEvent, needs?.tool, by: " ").nonEmpty ?? "a tool"
        let silence = Texts.silence(event.seconds(to: since))
        return "This is a guess: \(what) at \(moment.text(event)), and nothing after it for \(silence)."
    }

    /// "Open in Claude", with the account where there are several.
    func openText(among others: [Session]) -> String {
        let account = accountToOpenWith(among: others)
        return "Open in \(Texts.app(agent))" + (account.isEmpty ? "" : " (\(account))")
    }

    /// What of it its agent writes in a way that the watcher does not know.
    var unreadableText: String? {
        if unreadable.isEmpty { return nil }
        let names = unreadable.map { Self.unreadableNames[$0] ?? $0 }.joined(separator: ", ")
        return "\(names). \(Texts.agent(agent)) may write it in another way since an update."
    }

    /// The names of docs/protocol.md. One of a newer watcher shows as it is.
    private static let unreadableNames = [
        "tool_calls": "its tools", "task_list": "the task list", "question": "its questions",
        "pull_requests": "its pull requests", "app_link": "the link to its app",
        "remote_link": "the link for other devices", "tokens": "the use of tokens", "steps": "broken off turns",
        "account": "its account",
    ]
}

extension ShownProgress {
    /// "2/4", else "~60%". Nil when neither is known.
    var count: String? {
        total > 0 ? "\(done)/\(total)" : percent.map { percentText($0, isGuess: isGuess) }
    }

    /// The bar has the steps, which tell a percentage that was counted, but not one of its own.
    private var toldPercent: Int? { steps.isEmpty || hasOwnShare ? percent : nil }

    /// "~50% 2/4 · ~30 min", without the step, and without what is not known.
    var numbers: String { joined(known, leftText) }

    private var known: String {
        joined(toldPercent.map { percentText($0, isGuess: isGuess) }, total > 0 ? "\(done)/\(total)" : nil, by: " ")
    }

    /// "~50% 2/4 Share the database · 3 min", or "2/4 · ~30 min · Share the database · 3 min" beside a bar
    /// that has the steps, without what is not known.
    func text(_ moment: Moment) -> String {
        let left = leftText.map(withWait)
        let text = left == nil ? joined(known, step, by: " ") : joined(known, left, step)
        return isOld && !isStepReported ? "\(text) (out of date?)" : joined(text, moment.age(since))
    }

    /// The same, or only its numbers, with what I look for standing out: the percentage and the time left, unless
    /// they are old.
    func markedText(_ moment: Moment, hasStep: Bool = true) -> AttributedString {
        var text = AttributedString(hasStep ? text(moment) : numbers)
        if isLeftOld { return text }
        // Only the count is between them, so the first place is theirs.
        let share = isShareOld ? nil : toldPercent.map { percentText($0, isGuess: isGuess) }
        for part in [share, leftText].compactMap({ $0 }) {
            guard let place = text.range(of: part) else { continue }
            text[place].font = .subheadline.weight(.semibold)
            text[place].foregroundColor = isOverdue && part == leftText ? Tone.late.mark : .primary
        }
        return text
    }

    /// `markedText` in two: the percentage, where it begins with one, and all after it.
    func markedParts(_ moment: Moment, hasStep: Bool = true) -> (share: AttributedString?, rest: AttributedString) {
        let text = markedText(moment, hasStep: hasStep)
        guard let percent = toldPercent.map({ percentText($0, isGuess: isGuess) }),
            let place = text.range(of: percent), place.lowerBound == text.startIndex
        else { return (nil, text) }
        let after = text.characters[place.upperBound...].firstIndex { !" ·".contains($0) } ?? text.endIndex
        return (AttributedString(text[place]), AttributedString(text[after...]))
    }

    /// The count alone may be out of date. Without a report beside it the step says it.
    private var isOnlyCountOld: Bool { isOld && source == .both && isStepReported }

    /// The same for VoiceOver, which would read "2/4" as a fraction, and does not see that the bar is gray.
    func spoken(_ moment: Moment, hasStep: Bool = true) -> String {
        if isOfChecks { return "CI: " + joined("\(done) of \(total) jobs done", spokenLeft, by: ", ") }
        if isStopped { return "Tasks: " + joined("\(done) of \(total) done", spokenLeft, by: ", ") }
        if !hasStep {
            let old = isOld ? source == .report ? "before your last prompt" : "maybe out of date" : nil
            return "Progress: "
                + joined(
                    toldPercent.map { spokenPercent($0, isGuess: isGuess) },
                    total > 0 ? "\(done) of \(total) done" : nil, spokenLeft, old, by: ", ")
        }
        let age = since.map { at in
            moment.isJustNow(at) ? "just now" : isStepReported ? "\(moment.age(at)) ago" : moment.age(at)
        }
        let when =
            isStepReported
            ? age.map { "reported \($0)" } : isOld ? "maybe out of date" : age.map { "for \($0)" }
        let known = joined(
            toldPercent.map { spokenPercent($0, isGuess: isGuess) },
            total > 0 ? "\(done) of \(total) done" + (isOnlyCountOld ? " (maybe out of date)" : "") : nil,
            spokenLeft.map(withWait), step, when,
            source == .report && isOld ? "before your last prompt" : nil, by: ", ")
        return "Progress: \(known)"
    }

    /// "~30 min", ">30 min" when more may follow, or "∞ + 30 min" after a wait without a known end. As on the desktop
    /// without "left", so that it fits beside the bar.
    var leftText: String? {
        secondsLeft.map {
            !leftAfter.isEmpty
                ? Texts.waitLeft(seconds: $0)
                : secondsLeftFrom != nil
                    ? Texts.rangeLeft(least: secondsLeftFrom ?? 0, most: $0)
                    : isLeftAtLeast ? Texts.leastLeft(seconds: $0) : Texts.checksLeft(seconds: $0)
        }
    }

    /// "∞ + 30 min after !123 merges", when the work waits for something.
    private func withWait(_ left: String) -> String { leftAfter.isEmpty ? left : "\(left) after \(leftAfter)" }

    /// The same where the time left stands alone.
    var waitText: String? { leftAfter.isEmpty ? nil : "The time left starts after \(leftAfter)." }

    var spokenLeft: String? {
        guard let secondsLeft else { return nil }
        if isLeftAtLeast, secondsLeft >= 60 { return "at least \(Texts.duration(seconds: secondsLeft)) left" }
        if secondsLeft <= 0 { return Texts.overdue(seconds: secondsLeft) }
        if let secondsLeftFrom {
            let range = Texts.rangeLeft(least: secondsLeftFrom, most: secondsLeft).replacing("–", with: " to ")
            return (range.hasPrefix("<") ? "less than " : "about ") + "\(range.dropFirst()) left"
        }
        let text = Texts.checksLeft(seconds: secondsLeft)
        return text.hasPrefix("~") ? "about \(text.dropFirst()) left" : "less than a minute left"
    }
}

extension SessionProgress {
    /// "Progress: 13 of 20 done". Without the count when it is another than that of the tasks, which stand
    /// below: then it is only in the note.
    func title(hasCount: Bool = true) -> String {
        hasCount && total > 0 ? "Progress: \(done) of \(total) done" : "Progress"
    }

    /// "~65%" and "~30 min left", each only when it is known, and the same for VoiceOver.
    func numbers(left known: ShownProgress) -> [(text: String, spoken: String, isLate: Bool)] {
        var numbers: [(text: String, spoken: String, isLate: Bool)] = []
        if let percent {
            numbers.append((percentText(percent, isGuess: isGuess), spokenPercent(percent, isGuess: isGuess), false))
        }
        if let seconds = known.secondsLeft, let left = known.leftText, let spoken = known.spokenLeft {
            // There is room to say it in full.
            numbers.append((known.isOverdue ? spoken : leftOf(seconds: seconds, left), spoken, known.isOverdue))
        }
        return numbers
    }

    /// The goal, what it works on and what comes next, each only when it said so.
    var lines: [String] {
        [("Goal", goal), ("Now", now), ("Next", next)].filter { !$0.1.isEmpty }.map { "\($0.0): \($0.1)" }
    }
}

/// "~30 min left" of these seconds in `text`, and only "+5 min" or "overdue" when none are left.
private func leftOf(seconds: Int, _ text: String? = nil) -> String {
    let text = text ?? Texts.checksLeft(seconds: seconds)
    return seconds <= 0 ? text : "\(text) left"
}

/// "~60%" is a guess.
private func percentText(_ percent: Int, isGuess: Bool) -> String { isGuess ? "~\(percent)%" : "\(percent)%" }

private func spokenPercent(_ percent: Int, isGuess: Bool) -> String { isGuess ? "about \(percent)%" : "\(percent)%" }

extension WorkStatus {
    /// "8", of the pull request that it is about.
    var pullNumber: String { pull.split(separator: "/").last.map(String.init) ?? "" }

    /// What is left to do about a pull request or a branch. Nil for one that landed.
    var troubleText: String? {
        let pull = "#\(pullNumber)"
        switch (kind, reason) {
        case (.pullBlocked, .checksFailed): return "A check of \(pull) failed."
        case (.pullBlocked, .conflict): return "\(pull) has a conflict."
        case (.pullBlocked, .changesRequested): return "Changes were requested on \(pull)."
        case (.pullBlocked, _): return "\(pull) is blocked."
        case (.readyToMerge, _): return "\(pull) is ready to merge."
        case (.notLanded, .notPushed): return "\(branch) has work that is not pushed."
        case (.notLanded, _): return "\(branch) has work that no pull request has."
        case (.merged, _), (.tagPassed, _), (.pushed, _), (.unknown, _): return nil
        }
    }
}

extension PullStatus {
    var stateText: String {
        if status == "no_access" { return "no access" }
        if isOpen { return isDraft ? "draft" : "open" }
        return state == "merged" || state == "closed" ? state : "not read yet"
    }
}

extension PullStatus.Problem {
    var text: String {
        switch self {
        case .conflict: "conflict"
        case .changesRequested: "changes requested"
        case .checksFailed: "checks failing"
        }
    }
}

extension [PullStatus] {
    /// Of those of one state: "3 open", or the number of a single one, "#8 closed".
    var groupText: String {
        guard let first else { return "" }
        if count == 1 { return "#\(first.number) \(first.stateText)" }
        return "\(count) " + (first.isOpen && first.isDraft ? "drafts" : first.stateText)
    }
}

/// "queue 2, ~8 min"
func queueText(_ place: Int, secondsLeft: Int?) -> String {
    "queue \(place)" + (secondsLeft.map { ", " + Texts.checksLeft(seconds: $0) } ?? "")
}

extension PullWait {
    /// "2 in conflict", or "conflict" of a single one.
    var text: String {
        guard let count else {
            return switch kind {
            case .conflict: PullStatus.Problem.conflict.text
            case .checksFailed: PullStatus.Problem.checksFailed.text
            case .changesRequested: PullStatus.Problem.changesRequested.text
            case .approved: "approved"
            case .queue: queueText(place, secondsLeft: secondsLeft)
            }
        }
        return switch kind {
        case .conflict: "\(count) in conflict"
        case .checksFailed: "\(count) failing"
        case .changesRequested: "\(count) with changes requested"
        case .approved: "\(count) approved"
        case .queue: "\(count) in the queue"
        }
    }
}

extension PullsSummary {
    /// All of it, also what the line has no room for.
    var spoken: String {
        var parts: [String] = []
        if let checks {
            parts.append("\(checks.percentDone)% of the checks are done")
            if checks.failed > 0 { parts.append("\(checks.failed) failed") }
        }
        if let secondsLeft {
            parts.append(secondsLeft <= 0 ? Texts.overdue(seconds: secondsLeft) : leftOf(seconds: secondsLeft))
        }
        parts += live.map(\.groupText) + waits.map(\.text) + tags.map(\.name) + over.map(\.groupText)
        return parts.joined(separator: ", ")
    }
}

extension Checks {
    /// Each count, in full.
    var counts: [String] { texts([(passed, "passed")] + wrongOrGoingOn + [(skipped, "skipped")]) }

    /// What is wrong or goes on and the time left, else how many passed.
    func brief(polledAt: Instant?, now: Instant) -> String {
        let left = leftText(polledAt: polledAt, now: now)
        let news = texts(wrongOrGoingOn) + [left].compactMap { $0 }
        return (news.isEmpty ? texts([(passed, "passed")]) : news).joined(separator: ", ")
    }

    /// `brief`, in which a time left that is over stands out.
    func markedBrief(polledAt: Instant?, now: Instant) -> AttributedString {
        var text = AttributedString(brief(polledAt: polledAt, now: now))
        if let left = secondsLeft(polledAt: polledAt, now: now), left <= 0,
            let place = text.range(of: leftOf(seconds: left))
        {
            text[place].foregroundColor = Tone.late.mark
        }
        return text
    }

    /// `brief` for VoiceOver, which would read "+5 min" as it stands.
    func spokenBrief(polledAt: Instant?, now: Instant) -> String {
        let text = brief(polledAt: polledAt, now: now)
        guard let left = secondsLeft(polledAt: polledAt, now: now), left <= 0 else { return text }
        return text.replacing(leftOf(seconds: left), with: Texts.overdue(seconds: left))
    }

    func leftText(polledAt: Instant?, now: Instant) -> String? {
        secondsLeft(polledAt: polledAt, now: now).map { leftOf(seconds: $0) }
    }

    private var wrongOrGoingOn: [(Int, String)] { [(failed, "failed"), (running, "running"), (queued, "queued")] }

    private func texts(_ counts: [(Int, String)]) -> [String] {
        counts.filter { $0.0 > 0 }.map { "\($0.0) \($0.1)" }
    }
}
