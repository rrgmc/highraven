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

    /// What it asks of me. Nil when it asks nothing.
    var askText: String? {
        if state == .error { return "Its last turn failed." }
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

    /// Why it depends on me: the question, or the reason.
    func cardText(_ moment: Moment) -> String {
        if status.kind == .needsYou, let askText { return askText }
        return isStuck ? stuckText(moment) : status.troubleText ?? ""
    }

    func stuckText(_ moment: Moment) -> String {
        lastEventAt.map { "Nothing has come from it since \(moment.text($0))." }
            ?? "Nothing has come from it for a while."
    }

    /// How far a session is that works now. A report from before the last prompt says less than that it works.
    var progressAtWork: ShownProgress? {
        guard state == .working, status.kind != .waiting, let shown = shownProgress else { return nil }
        return shown.isReport && shown.isOld ? nil : shown
    }

    /// What a session at work does, else how long it has, and what one that waits is waiting for.
    func workingText(_ moment: Moment) -> String {
        let age = moment.age(stateSince)
        if status.kind == .waiting { return joined(Texts.reason(status).nonEmpty ?? Texts.status(.waiting), age) }
        if let progressAtWork { return progressAtWork.text(moment) }
        return joined(backgroundText ?? Texts.state(self), age)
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
            isProgressOutdated ? "It was asked something else since." : nil, by: " ")
    }

    /// What is left to do, and for how long.
    func finishText(_ moment: Moment) -> String { joined(status.troubleText, moment.age(stateSince)) }

    /// How long, after how its pull request stands when that is a draft or has no checks.
    func idleText(_ moment: Moment) -> String {
        joined(status.kind == .yourTurn && !status.pull.isEmpty ? Texts.status(status) : nil, moment.age(stateSince))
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
    /// "50% 2/4 Share the database · 3 min", without what is not known.
    func text(_ moment: Moment) -> String {
        let count = total > 0 ? "\(done)/\(total)" : nil
        let text = joined(percent.map { percentText($0, isGuess: isGuess) }, count, step, by: " ")
        return isOld && !isReport ? "\(text) (out of date?)" : joined(text, moment.age(since))
    }

    /// The same for VoiceOver, which would read "2/4" as a fraction, and does not see that the bar is grey.
    func spoken(_ moment: Moment) -> String {
        let age = since.map { moment.isJustNow($0) ? "just now" : isReport ? "\(moment.age($0)) ago" : moment.age($0) }
        let when = isReport ? age.map { "reported \($0)" } : isOld ? "maybe out of date" : age.map { "for \($0)" }
        let known = joined(
            percent.map { spokenPercent($0, isGuess: isGuess) }, total > 0 ? "\(done) of \(total) done" : nil, step,
            when, isReport && isOld ? "before your last prompt" : nil, by: ", ")
        return "Progress: \(known)"
    }
}

extension SessionProgress {
    /// "Progress: ~65%, 13 of 20 done"
    var title: String { title(percent.map { percentText($0, isGuess: isGuess) }) }
    var spokenTitle: String { title(percent.map { spokenPercent($0, isGuess: isGuess) }) }

    private func title(_ percent: String?) -> String {
        let known = joined(percent, total > 0 ? "\(done) of \(total) done" : nil, by: ", ")
        return known.isEmpty ? "Progress" : "Progress: \(known)"
    }

    /// The goal, what it works on and what comes next, each only when it said so.
    var lines: [String] {
        [("Goal", goal), ("Now", now), ("Next", next)].filter { !$0.1.isEmpty }.map { "\($0.0): \($0.1)" }
    }
}

/// "~60%" is a guess.
private func percentText(_ percent: Int, isGuess: Bool) -> String { isGuess ? "~\(percent)%" : "\(percent)%" }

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
        if first.kind == .needsYou { return "\(text) The session waits for you first." }
        // It asks for nothing, so no more is said of it.
        return kind == .yourTurn
            ? text : "\(text) If it is still there a minute after the session stops, it becomes the session’s status."
    }
}

extension PullStatus {
    var stateText: String {
        if status == "no_access" { return "no access" }
        if isOpen { return isDraft ? "draft" : "open" }
        return state == "merged" || state == "closed" ? state : "not read yet"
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
