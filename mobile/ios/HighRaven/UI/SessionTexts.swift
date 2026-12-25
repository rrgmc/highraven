import Meaning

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

    /// "Client work (the project's default)"
    var categoryText: String {
        if category.id == 0 { return Texts.uncategorized }
        return category.source == .project ? "\(category.name) (the project’s default)" : category.name
    }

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

    /// How old its report is, and how far it can be trusted.
    func reportText(_ moment: Moment) -> String {
        joined(
            progressAt.map { moment.isJustNow($0) ? "Reported just now." : "Reported \(moment.age($0)) ago." },
            progress?.isGuess == true ? "The percentage is its own guess." : nil,
            wasAskedSinceReport ? "It was asked something else since." : nil, nextReportText(moment), by: " ")
    }

    /// When it reports again. One can come late, and once one was left out, no other may come.
    private func nextReportText(_ moment: Moment) -> String? {
        guard let every = progress?.everySeconds, every > 0, let progressAt, state != .ended else { return nil }
        let due = moment.now.seconds(to: progressAt.adding(seconds: every))
        if due <= -every { return nil }
        return due > 0 ? "The next report is due in \(Texts.checksLeft(seconds: due))." : "The next report is due."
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

    /// "50% 2/4 Share the database · 3 min", or "50% 2/4 · ~30 min left · Share the database · 3 min", without
    /// what is not known.
    func text(_ moment: Moment) -> String {
        let count = total > 0 ? "\(done)/\(total)" : nil
        let known = joined(percent.map { percentText($0, isGuess: isGuess) }, count, by: " ")
        let left = secondsLeft.map(leftText)
        let text = left == nil ? joined(known, step, by: " ") : joined(known, left, step)
        return isOld && !isReport ? "\(text) (out of date?)" : joined(text, moment.age(since))
    }

    /// The same for VoiceOver, which would read "2/4" as a fraction, and does not see that the bar is grey.
    func spoken(_ moment: Moment) -> String {
        let age = since.map { moment.isJustNow($0) ? "just now" : isReport ? "\(moment.age($0)) ago" : moment.age($0) }
        let when = isReport ? age.map { "reported \($0)" } : isOld ? "maybe out of date" : age.map { "for \($0)" }
        let known = joined(
            percent.map { spokenPercent($0, isGuess: isGuess) }, total > 0 ? "\(done) of \(total) done" : nil,
            secondsLeft.map(spokenLeft), step,
            when, isReport && isOld ? "before your last prompt" : nil, by: ", ")
        return "Progress: \(known)"
    }
}

extension SessionProgress {
    /// "Progress: ~65%, 13 of 20 done, ~30 min left"
    func title(left: Int? = nil) -> String {
        title(percent.map { percentText($0, isGuess: isGuess) }, left.map(leftText))
    }
    func spokenTitle(left: Int? = nil) -> String {
        title(percent.map { spokenPercent($0, isGuess: isGuess) }, left.map(spokenLeft))
    }

    private func title(_ percent: String?, _ left: String?) -> String {
        let known = joined(percent, total > 0 ? "\(done) of \(total) done" : nil, left, by: ", ")
        return known.isEmpty ? "Progress" : "Progress: \(known)"
    }

    /// The goal, what it works on and what comes next, each only when it said so.
    var lines: [String] {
        [("Goal", goal), ("Now", now), ("Next", next)].filter { !$0.1.isEmpty }.map { "\($0.0): \($0.1)" }
    }
}

/// "~60%" is a guess.
private func percentText(_ percent: Int, isGuess: Bool) -> String { isGuess ? "~\(percent)%" : "\(percent)%" }

private func leftText(_ seconds: Int) -> String { "\(Texts.checksLeft(seconds: seconds)) left" }

private func spokenLeft(_ seconds: Int) -> String {
    let text = Texts.checksLeft(seconds: seconds)
    return text.hasPrefix("~") ? "about \(text.dropFirst()) left" : "less than a minute left"
}

private func spokenPercent(_ percent: Int, isGuess: Bool) -> String { isGuess ? "about \(percent)%" : "\(percent)%" }

extension SessionStatus {
    /// "8", of the pull request that it is about.
    var pullNumber: String { pull.split(separator: "/").last.map(String.init) ?? "" }

    /// What is left to do about a pull request or a branch. Nil for a status without a trouble.
    var troubleText: String? {
        let pull = "#\(pullNumber)"
        switch (kind, reason) {
        case (.pullBlocked, .checksFailed): return "A check of \(pull) failed."
        case (.pullBlocked, .conflict): return "\(pull) has a conflict."
        case (.pullBlocked, .changesRequested): return "Changes were requested on \(pull)."
        case (.pullBlocked, _): return "\(pull) is blocked."
        case (.readyToMerge, _): return "\(pull) is ready to merge."
        case (.yourTurn, .draft): return "\(pull) is a draft."
        case (.yourTurn, _): return "\(pull) has no check that passed."
        case (.notLanded, .notPushed): return "\(branch) has work that is not pushed."
        case (.notLanded, _): return "\(branch) has work that no pull request has."
        default: return nil
        }
    }

    /// The same of the second status, and what it means while the first one still goes on.
    func afterWorkText(beside first: SessionStatus) -> String? {
        guard let text = troubleText else { return nil }
        if first.kind == .needsYou || first.kind == .setAside { return "\(text) The session waits for you first." }
        // It asks for nothing, so no more is said of it.
        if kind == .yourTurn { return text }
        let rest = kind == .notLanded ? "30 minutes" : "a minute"
        return "\(text) If it is still there \(rest) after the session stops, it becomes the session’s status."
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

extension Checks {
    /// Each count, in full.
    var counts: [String] { texts([(passed, "passed")] + wrongOrGoingOn + [(skipped, "skipped")]) }

    /// What is wrong or goes on and the time left, else how many passed.
    func brief(polledAt: Instant?, now: Instant) -> String {
        let news = texts(wrongOrGoingOn) + [leftText(polledAt: polledAt, now: now)].compactMap { $0 }
        return (news.isEmpty ? texts([(passed, "passed")]) : news).joined(separator: ", ")
    }

    func leftText(polledAt: Instant?, now: Instant) -> String? {
        secondsLeft(polledAt: polledAt, now: now).map { "\(Texts.checksLeft(seconds: $0)) left" }
    }

    private var wrongOrGoingOn: [(Int, String)] { [(failed, "failed"), (running, "running"), (queued, "queued")] }

    private func texts(_ counts: [(Int, String)]) -> [String] {
        counts.filter { $0.0 > 0 }.map { "\($0.0) \($0.1)" }
    }
}
