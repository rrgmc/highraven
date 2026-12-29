import Foundation

/// How the app writes what the collector says: short, and as the desktop does. In English, whatever
/// the language of the system, so nothing here comes from a formatter that asks for it.
public enum Texts {
    public static let uncategorized = "Uncategorized"
    public static let allSessions = "All sessions"
    /// The work status of an archived session.
    public static let hidden = "Hidden"
    /// The badge after the title of a session with news.
    public static let newBadge = "New"
    /// The same, as a screen reader says it.
    public static let unseen = "New since you last looked"
    /// Between what is new in a timeline and what I have seen.
    public static let lookedHere = "You last looked here"
    private static let mayNeedYou = "May need you"

    public static func state(_ state: SessionState) -> String {
        switch state {
        case .idle, .finished: "Idle"  // a finished turn asked nothing
        case .working: "Working"
        case .needsInput: "Needs input"
        case .background: "Background"
        case .error: "Error"
        case .ended: "Ended"
        case .unknown: "Unknown"
        }
    }

    /// The state that its agent reported, or that it is a guess.
    public static func state(_ session: Session) -> String {
        session.mayNeedInput ? mayNeedYou : state(session.state)
    }

    public static func state(_ entry: Activity) -> String {
        entry.isInferred && entry.state == .needsInput ? mayNeedYou : state(entry.state)
    }

    public static func status(_ kind: StatusKind) -> String {
        switch kind {
        case .needsYou: "Needs you"
        case .pullBlocked: "PR blocked"
        case .readyToMerge: "Ready to merge"
        case .yourTurn: "Draft or no checks"
        case .notLanded: "Not landed"
        case .setAside: "Set aside"
        case .readyToArchive: "Ready to archive"
        case .merged: "Merged"
        case .waiting: "Waiting"
        case .working: "Working"
        case .idle: "Idle"
        case .ended: "Ended"
        case .unknown: "Unknown"
        }
    }

    /// Of one session. It only says how the pull request stands, and asks for nothing.
    public static func status(_ status: SessionStatus) -> String {
        switch (status.kind, status.reason) {
        case (.yourTurn, .draft): "Draft PR"
        case (.yourTurn, .open): "PR has no checks"
        default: self.status(status.kind)
        }
    }

    /// The status, or the state in place of "Needs you" and "Working", which say less.
    public static func badge(_ session: Session) -> String {
        switch session.status.kind {
        case .needsYou, .working: state(session)
        default: status(session.status)
        }
    }

    /// What a status is about: "#8: conflict", "cart: not pushed". Empty when its name says it all.
    public static func reason(_ status: SessionStatus) -> String {
        let what = status.pull.isEmpty ? status.branch : pullNumber(status.pull)
        let why =
            switch status.reason {
            case .notSaid: ""
            case .checksFailed: "a check failed"
            case .conflict: "conflict"
            case .changesRequested: "changes requested"
            case .queue: "in the merge queue"
            case .checks: "waits on its checks"
            case .review: "waits on a review"
            case .forge: "not known yet whether it can be merged"
            case .open: "open"
            case .draft: "a draft"
            case .noPull: "no pull request"
            case .notPushed: "not pushed"
            }
        return [what, why].filter { !$0.isEmpty }.joined(separator: ": ")
    }

    /// "claude-opus-5-6, medium effort". Empty when the model is not known.
    public static func model(_ tokens: Tokens) -> String {
        tokens.model.isEmpty || tokens.effort.isEmpty ? tokens.model : "\(tokens.model), \(tokens.effort) effort"
    }

    /// Until when the cache is warm, or what the next prompt costs since it went cold. Empty when that is not known,
    /// while a turn uses it, and once the session has ended.
    public static func cache(of session: Session, now: Instant, in zone: TimeZone) -> String {
        guard let cache = session.cache, session.state != .working, session.state != .ended else { return "" }
        let until = moment(cache.until, now: now, in: zone)
        if now < cache.until { return "The cache stays warm until \(until)." }
        let cold = "The cache went cold at \(until)."
        return cache.tokens == 0
            ? cold : "\(cold) The next prompt writes about \(tokens(cache.tokens)) tokens to it again."
    }

    /// Which token does not work, what that means and when it is tried again, in sentences.
    public static func forgeTrouble(_ trouble: ForgeTrouble, now: Instant, in zone: TimeZone) -> String {
        let host = trouble.host
        let owners = trouble.owners.joined(separator: ", ")
        // The time can be over while the collector is asking.
        let until = trouble.until.flatMap { $0 > now ? moment($0, now: now, in: zone) : nil }
        if trouble.trouble == ForgeTrouble.rateLimited {
            return "\(host) takes no more questions\(owners.isEmpty ? "" : " about \(owners)") for now. "
                + "Its pull requests and checks can be out of date\(until.map { " until \($0)" } ?? "")."
        }
        let what =
            if trouble.trouble == ForgeTrouble.rejected {
                "\(host) rejects the collector's token\(owners.isEmpty ? "" : " for \(owners)")."
            } else if owners.isEmpty {
                // From a newer collector.
                "The collector's token for \(host) does not work."
            } else {
                "The collector's token for \(host), \(owners), does not work."
            }
        return "\(what) Its pull requests and checks are out of date.\(until.map { " Next try: \($0)." } ?? "")"
    }

    /// What goes on in the background: "2 subagents, waits on CI". Empty when nothing does.
    public static func background(subagents: Int, waitPr: String, background: Bool) -> String {
        var parts: [String] = []
        if subagents > 0 { parts.append(subagents == 1 ? "1 subagent" : "\(subagents) subagents") }
        if background { parts.append("a background task") }
        switch waitPr {
        case "": break
        case Session.waitOnCI, Session.waitOnRun: parts.append("waits on CI")
        default: parts.append("waits on CI of \(pullNumber(waitPr))")
        }
        return parts.joined(separator: ", ")
    }

    /// What happened, in a few words: "Started", "was working".
    public static func activity(_ entry: Activity, in zone: TimeZone) -> String {
        switch entry.kind {
        case .need: return need(entry, in: zone)
        case .steps: return steps(entry.steps)
        case .pull: return pullRequest(entry.pull)
        case .tag: return "Pushed the tag \(entry.tag)"
        case .compact: return "The context was compacted"
        case .start:
            switch entry.detail {
            case "resume": return "Resumed"
            case "clear": return "Started after a clear"
            default: return "Started"
            }
        case .end: return "Ended"
        case .stuck: return "Possibly stuck"
        case .summary: return entry.summarySource == .manual ? "Summary, on request" : "Summary"
        case .notice:
            switch entry.detail {
            case "needs_input": return "Notified: needs input"
            case "may_need_input": return "Notified: may need input"
            case "error": return "Notified: error"
            case "stuck": return "Notified: possibly stuck"
            case "ci_failed": return "Notified: CI failed"
            case "pr_merged": return "Notified: merged"
            case "turn_finished": return "Notified: turn finished"
            default: return "Notified"
            }
        case .state:
            let reason = activityReason(entry)
            return reason.isEmpty ? entry.from.map { "was \(state($0).lowercased())" } ?? "" : reason
        }
    }

    /// "Asked: Which one?", "Asked for approval: Bash", "Failed: The model's server failed"
    private static func need(_ entry: Activity, in zone: TimeZone) -> String {
        if let failure = entry.failure {
            // As it was then, so a limit says when it is over.
            let why = self.failure(failure, now: entry.time.orOldest, in: zone)
            return why.isEmpty ? "Failed" : "Failed: \(why)"
        }
        let asked = asked(reason: entry.reason, question: entry.question)
        if !asked.isEmpty { return "Asked: \(asked)" }
        let what = entry.reason == "approval" ? "Asked for approval" : "Asked for an answer"
        return entry.tool.isEmpty ? what : "\(what): \(entry.tool)"
    }

    /// "Finished: Draw it", "Finished 2 steps: Draw it, Test it"
    static func steps(_ steps: [String]) -> String {
        let names = steps.joined(separator: ", ")
        return steps.count == 1 ? "Finished: \(names)" : "Finished \(steps.count) steps: \(names)"
    }

    /// "Pull request example/shop#8"
    private static func pullRequest(_ url: String) -> String {
        guard mayOpen(.pullRequest, url) else { return "Pull request" }
        // https:, nothing, the host, the repository, "pull" or "-/merge_requests", the number
        let parts = url.split(separator: "/", omittingEmptySubsequences: false)
        let after = parts[parts.count - 2] == "pull" ? 2 : 3
        return "Pull request \(parts[3..<(parts.count - after)].joined(separator: "/"))\(pullNumber(url))"
    }

    /// What a turn does or did: "Working for 5 min", "Worked 35 s".
    public static func turn(_ turn: SessionTurn, now: Instant) -> String {
        // What came before its first entry is not known.
        if !turn.goesOn { return turn.isCut ? "Worked" : "Worked \(silence(turn.workedSeconds))" }
        if turn.last.kind == .stuck { return "Possibly stuck" }
        let seconds = turn.since.seconds(to: now)
        return seconds < minute ? state(turn.last) : "\(state(turn.last)) for \(duration(seconds: seconds))"
    }

    /// "waited 26 s". Empty when it did not.
    public static func waited(_ turn: SessionTurn) -> String {
        turn.waitedSeconds > 0 ? "waited \(silence(turn.waitedSeconds))" : ""
    }

    public static func idle(for seconds: Int) -> String { "Idle for \(duration(seconds: seconds))" }

    /// "2 turns, waited for you once". Empty without any.
    public static func turnsOfDay(_ turns: Int, waits: Int) -> String {
        if turns <= 0 { return "" }
        let text = turns == 1 ? "1 turn" : "\(turns) turns"
        if waits <= 0 { return text }
        return waits == 1 ? "\(text), waited for you once" : "\(text), waited for you \(waits) times"
    }

    static func times(_ text: String, _ count: Int) -> String { "\(text) (\(count) times)" }

    static func more(_ count: Int) -> String { "and \(count) more" }

    /// Of a change of state, what there is to say besides the two states: "waits on CI". Mostly empty.
    public static func activityReason(_ entry: Activity) -> String {
        switch entry.detail {
        case "cap": return "gave up waiting on CI"
        case "merged": return "the wait on CI is over: merged"
        case "closed": return "the wait on CI is over: closed"
        case "failed": return "the wait on CI is over: a check failed"
        case "conflict": return "the wait on CI is over: a conflict"
        case "changes_requested": return "the wait on CI is over: changes requested"
        case "quiet": return "its work in the background went quiet"
        default: break
        }
        let goesOn = background(subagents: entry.subagents, waitPr: entry.waitPr, background: entry.background)
        if !goesOn.isEmpty { return goesOn }
        guard entry.from == entry.state else { return "" }
        // It was a guess until the agent said so itself. Else it moved after being possibly stuck.
        return entry.state == .needsInput ? "it says so now" : "going on"
    }

    /// The state of a line of the activity: "Idle after 2 min", or what happened when that is no change of
    /// state. `worked` is that of the line (`Feed.Row.entry`).
    public static func feed(_ entry: Activity, worked: Int?, in zone: TimeZone) -> String {
        guard entry.kind == .state else { return activity(entry, in: zone) }
        let state = state(entry)
        if entry.isForMe { return state }
        let reason = activityReason(entry)
        if !reason.isEmpty { return "\(state): \(reason)" }
        return worked.map { "\(state) after \(silence($0))" } ?? state
    }

    /// What a session asks: its question, or that it has a plan to approve. Empty for any other wait.
    public static func asked(reason: String, question: String) -> String {
        question.isEmpty && reason == Needs.planReason ? "Plan to approve" : question
    }

    /// Why the last turn of a session failed. Empty when it did not, and when nothing is known of it.
    public static func failure(_ session: Session, now: Instant, in zone: TimeZone) -> String {
        guard session.state == .error, let failure = session.failure else { return "" }
        return self.failure(failure, now: now, in: zone)
    }

    private static func failure(_ failure: Failure, now: Instant, in zone: TimeZone) -> String {
        switch failure.reason {
        case Failure.limitReason: limit(failure, now: now, in: zone)
        case "too_many": "Too many requests at once"
        case "sign_in": "Its sign-in does not work"
        case "billing": "Trouble with the payment"
        case "server": "The model's server failed"
        case "model": "The model is not available"
        case "too_long": "The reply was too long"
        case "refused": "The request was refused"
        case "max_steps": "It reached its limit of steps"
        case "max_tokens": "It reached its limit of tokens"
        default: ""
        }
    }

    /// "5-hour limit, resets at 07:00", and "5-hour limit, over since 07:00" afterwards.
    private static func limit(_ failure: Failure, now: Instant, in zone: TimeZone) -> String {
        let name =
            switch failure.limit {
            case "five_hours": "5-hour limit"
            case "week": "Weekly limit"
            case "model_week": "Weekly limit of the model"
            default: "Usage limit"
            }
        guard let until = failure.until else { return name }
        if until <= now { return "\(name), over since \(moment(until, now: now, in: zone))" }
        let day = LocalDate(until, in: zone)
        let on = day == LocalDate(now, in: zone) ? "" : "on \(shortDay(day)) "
        return "\(name), resets \(on)at \(clock(until, in: zone))"
    }

    /// "Claude Code"
    public static func agent(_ agent: String) -> String {
        switch agent {
        case "claude": "Claude Code"
        case "gemini": "Gemini CLI"
        default: agent.prefix(1).uppercased() + agent.dropFirst()
        }
    }

    /// "Claude": the agent's own app or page.
    public static func app(_ agent: String) -> String { agent == "claude" ? "Claude" : self.agent(agent) }

    /// Of tokens: "870", "9.5k", "252k", "1.3M". Cut, never rounded up.
    public static func tokens(_ count: Int) -> String {
        switch count {
        case ..<1_000: "\(count)"
        case ..<10_000: oneDecimal(count, 1_000) + "k"
        case ..<1_000_000: "\(count / 1_000)k"
        case ..<10_000_000: oneDecimal(count, 1_000_000) + "M"
        default: "\(count / 1_000_000)M"
        }
    }

    public static func percent(_ part: Int, of all: Int) -> String {
        if all <= 0 || part <= 0 { return "0%" }
        if part >= all { return "100%" }
        // In double width, as a number from another computer can be of any size.
        return "\(all.dividingFullWidth(part.multipliedFullWidth(by: 100)).quotient)%"
    }

    /// How long ago: "now", "3 min", "2 h", "5 d". Empty when it is not known.
    public static func age(_ then: Instant?, now: Instant) -> String {
        guard let then else { return "" }
        // A little in the future is another computer's clock, and reads as now.
        let seconds = then.seconds(to: now)
        switch seconds {
        case ..<minute: return "now"
        case ..<hour: return "\(seconds / minute) min"
        case ..<(2 * day): return "\(seconds / hour) h"
        default: return "\(seconds / day) d"
        }
    }

    /// "0 min", "45 min", "1 h 5 min"
    public static func duration(seconds: Int) -> String {
        let minutes = max(0, seconds) / minute
        if minutes < 60 { return "\(minutes) min" }
        return minutes % 60 == 0 ? "\(minutes / 60) h" : "\(minutes / 60) h \(minutes % 60) min"
    }

    /// The same, with short ones in seconds: "20 s".
    public static func silence(_ seconds: Int) -> String {
        seconds < 2 * minute ? "\(seconds) s" : duration(seconds: seconds)
    }

    /// Until the checks, or the work that a session reported, end: "<1 min", "~3 min", "~1 h 5 min".
    public static func checksLeft(seconds: Int) -> String {
        seconds < minute ? "<1 min" : "~" + duration(seconds: seconds + minute - 1)
    }

    /// The least that it takes, as more may follow: ">3 min".
    public static func leastLeft(seconds: Int) -> String { ">" + duration(seconds: seconds) }

    /// Of the work that follows a wait whose end nobody knows: "∞ + 3 min".
    public static func waitLeft(seconds: Int) -> String {
        "∞ + " + checksLeft(seconds: seconds).trimmingPrefix("~")
    }

    /// Of a filter: "last 24 h".
    public static func maxAge(_ age: Duration) -> String {
        let seconds = age.wholeSeconds
        if seconds <= 0 { return "any time" }
        if seconds % day == 0 && seconds > day { return "last \(seconds / day) d" }
        if seconds % hour == 0 { return "last \(seconds / hour) h" }
        return "last \(max(1, seconds / minute)) min"
    }

    /// The time of day in the zone: "14:32". Empty when it is not known.
    public static func clock(_ time: Instant?, in zone: TimeZone) -> String {
        guard let minutes = time?.minuteOfDay(in: zone) else { return "" }
        return "\(digits(minutes / 60)):\(digits(minutes % 60))"
    }

    /// The same, with its day when that is another one than today: "Sep 7 10:00".
    public static func moment(_ time: Instant?, now: Instant, in zone: TimeZone) -> String {
        guard let time else { return "" }
        let day = LocalDate(time, in: zone)
        let clock = clock(time, in: zone)
        return day == LocalDate(now, in: zone) ? clock : "\(shortDay(day)) \(clock)"
    }

    /// The same of a time to come, with its weekday while that says which day: "Sat 15:00".
    static func momentAhead(_ time: Instant, now: Instant, in zone: TimeZone) -> String {
        let day = LocalDate(time, in: zone)
        // Seven days ahead has the name of today.
        guard (1...6).contains(day.dayNumber - LocalDate(now, in: zone).dayNumber) else {
            return moment(time, now: now, in: zone)
        }
        return "\(days[day.weekday].prefix(3)) \(clock(time, in: zone))"
    }

    /// The same with the time of the oldest news: "New since you last looked (news from 14:02)".
    public static func unseen(_ since: Instant?, now: Instant, in zone: TimeZone) -> String {
        "\(unseen) (news from \(moment(since, now: now, in: zone)))"
    }

    /// "Sep 7"
    public static func shortDay(_ day: LocalDate) -> String { "\(shortMonths[day.month - 1]) \(day.day)" }

    /// A heading: "Today", "Yesterday", "Monday, December 14".
    public static func day(_ day: LocalDate, today: LocalDate) -> String {
        if day == today { return "Today" }
        if day.adding(days: 1) == today { return "Yesterday" }
        let name = "\(days[day.weekday]), \(months[day.month - 1]) \(day.day)"
        return day.year == today.year ? name : "\(name), \(day.year)"
    }

    /// "On Hold", of the ID of a level: of the default one for "", which a session has that I said nothing of.
    public static func level(_ choices: AttentionChoices, _ id: String) -> String {
        let name = choices.level(id)?.name ?? ""
        if !name.isEmpty { return name }
        return id.isEmpty ? "(no level)" : words(of: id)
    }

    public static func switchName(_ choices: AttentionChoices, _ id: String) -> String {
        let name = choices.theSwitch(id)?.name ?? ""
        return name.isEmpty ? words(of: id) : name
    }

    /// How long something has been so: "for 12 days". Empty when it is not known.
    public static func lasting(_ since: Instant?, now: Instant) -> String {
        guard let since else { return "" }
        func several(_ count: Int, _ what: String) -> String { "for \(count) \(what)\(count == 1 ? "" : "s")" }
        let seconds = since.seconds(to: now)
        switch seconds {
        case ..<minute: return "since just now"  // or a little in the future, by another computer's clock
        case ..<hour: return several(seconds / minute, "minute")
        case ..<day: return several(seconds / hour, "hour")
        default: return several(seconds / day, "day")
        }
    }

    /// "On Hold for 12 days: waits for the design team"
    public static func attention(_ choices: AttentionChoices, _ attention: SessionAttention, now: Instant) -> String {
        let level = [level(choices, attention.level), lasting(attention.since, now: now)]
            .filter { !$0.isEmpty }.joined(separator: " ")
        let note = oneLine(attention.note)
        return note.isEmpty ? level : "\(level): \(note)"
    }

    /// "on_hold" as "On hold": better than nothing for one that the list does not have.
    private static func words(of id: String) -> String {
        let words = id.replacing("_", with: " ")
        return words.prefix(1).uppercased() + words.dropFirst()
    }

    /// What a view of the hours counts, as the beginning of "Working, of all sessions together".
    public static func counted(_ count: HoursCount) -> String {
        var parts = [count.waiting ? "Working and waiting for my answer" : "Working"]
        if count.waiting && count.longestWait != .zero {
            parts.append("a wait for \(duration(seconds: count.longestWait.wholeSeconds)) at most")
        }
        if !count.background { parts.append("not while only subagents or its own tasks run") }
        return parts.joined(separator: ", ") + ","
    }

    private static let minute = 60
    private static let hour = 60 * minute
    private static let day = 24 * hour

    private static let days = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
    private static let months = [
        "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
        "November", "December",
    ]
    private static let shortMonths = [
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    ]

    /// Rounded down, and without the decimal when it is zero.
    private static func oneDecimal(_ value: Int, _ unit: Int) -> String {
        let tenths = value * 10 / unit
        return tenths % 10 == 0 ? "\(tenths / 10)" : "\(tenths / 10).\(tenths % 10)"
    }

    /// "#8", of a pull request's address.
    private static func pullNumber(_ url: String) -> String { "#" + lastPart(of: url) }
}
