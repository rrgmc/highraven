import Board
import Meaning
import SwiftUI

/// The details of the session that is open, over the list or the board.
///
/// Its toolbar has the menu of the session (docs/mobile.md, "A session").
struct SessionPage: View {
    /// The name of its list in `BoardLook.tops`.
    static let list = "details"

    let parts: BoardParts
    let actions: ShellActions
    /// The page still shows for a moment after it was closed.
    @State private var last = Held<OpenSession?>()

    var body: some View {
        let state = parts.board.state
        let now = parts.desk.open
        if let open = last.take(now, isHeld: now == nil) {
            page(state, open)
                // Another session begins at its top.
                .id(open.target)
                .toolbar {
                    // One that the collector does not know has nothing to change.
                    if let session = open.session, open.found != .unknown, open.found != .otherCollector {
                        ToolbarItem(placement: .primaryAction) { SessionMenuButton(session: session, parts: parts) }
                    }
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .safeAreaInset(edge: .top, spacing: 0) {
                    if let name = state.collector?.name {
                        LinkBanner(state: state, name: name, actions: actions)
                    }
                }
        }
    }

    @ViewBuilder
    private func page(_ state: BoardState, _ open: OpenSession) -> some View {
        let name = state.collector?.name ?? ""
        if open.found == .otherCollector {
            elsewhere(open.target)
        } else if let session = open.session {
            Details(parts: parts, state: state, open: open, session: session)
                .safeAreaInset(edge: .top, spacing: 0) {
                    if open.found == .unknown {
                        Note("\(name) does not know this session any more. This is how it was last.")
                    } else if session.isArchived {
                        ArchivedNote(session: session, parts: parts)
                    }
                }
        } else if open.found == .unknown {
            message("\(name) does not know this session", "It may belong to another collector, or it was deleted.")
        } else if state.isLive || !state.isLoaded {
            message("Loading…")
        } else {
            message("This session is not in what was loaded last. It shows once \(name) answers.")
        }
    }

    @ViewBuilder
    private func elsewhere(_ target: SessionTarget) -> some View {
        if let collector = target.collector, let name = actions.collectorName(collector) {
            Centered {
                Heading("This session is on \(name)")
                Text("Another collector shows now.").foregroundStyle(.secondary)
                Button("Show \(name)") { actions.show(collector) }
                    .buttonStyle(.borderedProminent)
                    .padding(.top, 8)
            }
        } else {
            message("This device is not paired with that collector any more")
        }
    }

    private func message(_ title: String, _ text: String? = nil) -> some View {
        Centered {
            Text(title).font(.title3.bold()).accessibilityAddTraits(.isHeader)
            if let text { Text(text).foregroundStyle(.secondary) }
        }
    }
}

private struct Note: View {
    let text: String

    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
            .font(.callout)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(Color(.secondarySystemBackground))
    }
}

/// Everything that is known of one session, as it goes on.
private struct Details: View {
    let parts: BoardParts
    let state: BoardState
    let open: OpenSession
    let session: Session
    @State private var timelineRows = Memo<TimelineKey, [Timeline.Row]>()
    /// The last news, which keeps its place once it is seen.
    @State private var news = Held<Instant?>()

    private struct TimelineKey: Equatable {
        var timeline: Timeline?
        var zone: TimeZone
        var look: Instant?
    }

    var body: some View {
        AtMoment(state: state) { moment in
            KeptScroll(name: SessionPage.list, look: parts.look) {
                Group {
                    Header(session: session, moment: moment).id("header")
                    Question(session: session, others: state.data.sessions, moment: moment).id("ask")
                    if let progress = session.reportToShow(now: moment.now) {
                        Reported(session: session, progress: progress, moment: moment).id("progress")
                    }
                    if !session.tasks.isEmpty { Tasks(session: session, moment: moment).id("tasks") }
                    let subagents = Subagents(of: session, now: moment.now)
                    if !subagents.lines.isEmpty {
                        SubagentList(running: session.subagents, subagents: subagents, isLive: state.isLive)
                            .id("subagents")
                    }
                    if !session.summary.isEmpty { Summary(session: session, moment: moment).id("summary") }
                    let repos = session.repoLines
                    if !repos.isEmpty { Repositories(repos: repos, now: moment.now).id("repos") }
                    let times =
                        open.receivedAt.map { session.times(until: moment.now, receivedAt: $0) } ?? session.times
                    let days = open.timeline?.history.days ?? []
                    if !times.isEmpty || !days.isEmpty {
                        WorkingTime(times: times, days: days, moment: moment).id("times")
                    }
                    if let tokens = session.tokens { TokenUse(tokens: tokens, cache: Texts.cache(of: session, now: moment.now, in: moment.zone)).id("tokens") }
                    About(
                        session: session, news: news.take(session.unseenSince, isHeld: !session.isUnseen),
                        moment: moment
                    )
                    .id("about")
                    SectionTitle("Timeline").id("timeline")
                }
                .inColumn()
                ForEach(
                    timelineRows(TimelineKey(timeline: open.timeline, zone: moment.zone, look: open.look)) {
                        open.timeline?.rows(in: moment.zone, look: open.look) ?? []
                    }
                ) { row in
                    TimelineRow(row: row, moment: moment).inColumn()
                }
                TimelineEnd(state: state, open: open, desk: parts.desk, moment: moment).inColumn().id("end")
            }
        }
    }
}

extension View {
    /// In the middle of a wide place, no wider than one can read.
    fileprivate func inColumn() -> some View {
        frame(maxWidth: 720, alignment: .leading).frame(maxWidth: .infinity)
    }
}

private struct Header: View {
    let session: Session
    let moment: Moment

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(session.shownTitle)
                .font(.title2.bold())
                .textSelection(.enabled)
                .accessibilityAddTraits(.isHeader)
            Flow {
                StatusBadge(session: session)
                // What its agent reported, for one that I set aside.
                if session.isSetAside {
                    Badge(Texts.state(session), session.isLeftOut ? .neutral : Tone(session.state))
                }
                let since = moment.since(session.stateSince)
                if !since.isEmpty { Text(since).quiet(lines: 3) }
                if let background = session.backgroundText { Text(background).quiet(lines: 3) }
                AttentionBadges(session: session)
                if session.category.id != 0 { CategoryMark(category: session.category) }
            }
            AttentionLines(session: session, moment: moment)
            // All of them, whatever the layout of the lists leaves out.
            Flow {
                ForEach(session.allPills, id: \.level) { pill in
                    if let field = pill.field { FieldPill(field, pill.value) }
                }
            }
            ChangeUnderWay(sessionId: session.id)
            // How its work stands is no part of the status, so only what it left is said here.
            if let work = session.work, work.isLeft, let trouble = work.troubleText {
                Text(trouble).font(.subheadline)
            }
            if session.isStuck { Text(session.stuckText(moment)).font(.subheadline) }
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
    }
}

/// A part of the details, with its name above it.
private struct Part<Content: View>: View {
    let title: String
    @ViewBuilder var content: Content

    init(_ title: String, @ViewBuilder content: () -> Content) {
        self.title = title
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            SectionTitle(title)
            VStack(alignment: .leading, spacing: 8) { content }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(16)
                .background(Color(.secondarySystemBackground), in: .rect(cornerRadius: 14))
                .padding(.horizontal, 12)
        }
    }
}

/// What it asks, in full, or why it stopped, and where it can be answered: never here.
private struct Question: View {
    let session: Session
    let others: [Session]
    let moment: Moment
    @Environment(\.parts) private var parts

    var body: some View {
        let page = session.open.web
        if let ask = session.askText(moment) {
            Part(title) {
                Text(ask).textSelection(.enabled)
                ForEach(session.answers.indices, id: \.self) { Text("• \(session.answers[$0])").font(.subheadline) }
                if session.mayNeedInput { Text(session.guessText(moment)).quiet(lines: nil) }
                // A level can leave out what it asks from now on too.
                if session.isSetAside && !session.isApart {
                    Text("It counts again when it asks something new.").quiet(lines: nil)
                } else if session.isLeftOut {
                    Text("Its level leaves it out, so it does not count as one that needs you.").quiet(lines: nil)
                }
                if session.asksMeanwhile { Text("This can wait: its work goes on meanwhile.").quiet(lines: nil) }
                if !page.isEmpty {
                    openButton(page)
                } else {
                    Text("Answer it where the session runs.").quiet(lines: nil)
                    if session.agent == "claude" {
                        Text("To open it from here, type /remote-control in the session.").quiet(lines: nil)
                    }
                }
            }
        } else if !page.isEmpty {
            // It can be opened at any time, not only for a question.
            openButton(page)
                .padding(.horizontal, 16)
                .padding(.vertical, 4)
        }
    }

    private func openButton(_ page: String) -> some View {
        LinkButton(session.openText(among: others), .web, page) { parts?.openedElsewhere(session) }
    }

    private var title: String {
        if session.isSetAside { return "Set aside for later" }
        if session.state == .error { return "Its turn failed" }
        if session.asksMeanwhile { return "Asks you" }
        if session.mayNeedInput { return "May wait for you" }
        return session.needsApproval ? "Waits for your approval" : "Waits for an answer"
    }
}

/// What the session said when it was asked how far it is.
private struct Reported: View {
    let session: Session
    let progress: SessionProgress
    let moment: Moment

    var body: some View {
        let isOld = session.isProgressOutdated(now: moment.now)
        let shown = session.shownProgress(now: moment.now)
        let known =
            shown.flatMap { $0.hasReport ? $0 : nil }
            ?? ShownProgress(secondsLeft: session.reportedLeft(now: moment.now), after: progress.after)
        let numbers = progress.numbers(left: known)
        Part(progress.title(hasCount: !session.reportsAnotherCount)) {
            // What I look for first, so they are large.
            if !numbers.isEmpty {
                Flow(spacing: 16) {
                    ForEach(numbers, id: \.text) {
                        Text($0.text)
                            .font(.title3.weight(.semibold))
                            .foregroundStyle($0.isLate ? Tone.late.mark : isOld ? Color.secondary : Color.primary)
                            .accessibilityLabel($0.spoken)
                    }
                }
            }
            if let shown, shown.hasReport || !shown.steps.isEmpty {
                ProgressBars(progress: shown, look: .page)
            } else if let percent = progress.percent {
                Meter(percent: percent, isOld: isOld, look: .page)
            }
            if let wait = known.waitText { Text(wait).font(.subheadline) }
            ForEach(progress.lines, id: \.self) { Text($0).font(.subheadline).textSelection(.enabled) }
            ForEach(progress.steps.indices, id: \.self) {
                TaskLine(task: progress.steps[$0], isWorking: !isOld, mayBeOver: isOld, moment: moment)
            }
            let notes = session.reportText(moment)
            if !notes.isEmpty { Text(notes).quiet(lines: nil) }
        }
    }
}

private struct Tasks: View {
    let session: Session
    let moment: Moment

    var body: some View {
        Part(session.tasksTitle) {
            if let bar = session.tasksBar(now: moment.now) {
                ProgressBars(progress: bar, look: .tasks).padding(.bottom, 4)
            }
            ForEach(session.tasks.indices, id: \.self) {
                TaskLine(
                    task: session.tasks[$0], isWorking: session.state == .working,
                    mayBeOver: session.tasksMayBeOutOfDate, moment: moment)
            }
            let notes = joined(outOfDate, session.tasksAgeText(moment), left, by: " ")
            if !notes.isEmpty { Text(notes).quiet(lines: nil) }
        }
    }

    private var outOfDate: String? {
        session.tasksMayBeOutOfDate
            ? "Out of date? It was not updated after the context was compacted at \(moment.text(session.compactedAt))."
            : nil
    }

    private var left: String? {
        session.listLeft(now: moment.now).map {
            let range = Texts.rangeLeft(least: $0.least, most: $0.most)
            let about = range.hasPrefix("<") ? "less than" : "about"
            return "Its steps may end in \(about) \(range.dropFirst()), going by earlier lists."
        }
    }
}

/// A step of a list: how it stands, and for how long it goes on.
private struct TaskLine: View {
    let task: SessionTask
    let isWorking: Bool
    /// The list may be out of date.
    let mayBeOver: Bool
    let moment: Moment

    var body: some View {
        let isCurrent = task.status == .inProgress
        let isGoingOn = isCurrent && isWorking
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            mark(isGoingOn: isGoingOn)
                .frame(width: 18)
            Text(task.text)
                .font(.subheadline.weight(isCurrent && !mayBeOver ? .semibold : .regular))
                .foregroundStyle(isCurrent || task.status == .pending ? .primary : .secondary)
                .frame(maxWidth: .infinity, alignment: .leading)
                .accessibilityLabel(spoken)
            if isGoingOn, let since = task.startedAt { Text(moment.age(since)).quiet() }
        }
        .accessibilityElement(children: .combine)
    }

    @ViewBuilder
    private func mark(isGoingOn: Bool) -> some View {
        switch task.status {
        case .completed: symbol("checkmark", mayBeOver ? .neutral : .good)
        case .failed: symbol("xmark", mayBeOver ? .neutral : .bad)
        case .inProgress: Dot((isGoingOn && !mayBeOver ? Tone.busy : .neutral).mark).asLetter()
        case .pending: Dot(Tone.neutral.mark, isOutline: true).asLetter()
        }
    }

    private func symbol(_ name: String, _ tone: Tone) -> some View {
        Image(systemName: name)
            .font(.footnote.weight(.bold))
            .foregroundStyle(tone.mark)
            .accessibilityHidden(true)
    }

    private var spoken: String {
        switch task.status {
        case .completed: "Done: \(task.text)"
        case .failed: "Failed: \(task.text)"
        case .inProgress: "In progress: \(task.text)"
        case .pending: "To do: \(task.text)"
        }
    }
}

extension View {
    /// Of a dot in a line of text: it stands on the line, where small letters are.
    func asLetter() -> some View { alignmentGuide(.firstTextBaseline) { $0[.bottom] - 1 } }
}

/// Who works for the session, each under the one that started it.
private struct SubagentList: View {
    /// So that there is still room for the text.
    private static let deepest = 4

    let running: Int
    let subagents: Subagents
    let isLive: Bool

    var body: some View {
        Part(running == 0 ? "Subagents" : "Subagents: \(running) running") {
            ForEach(subagents.lines.indices, id: \.self) { line(subagents.lines[$0]) }
            if subagents.others > 0 {
                Text("And \(subagents.others) more, of which nothing else is known.").quiet(lines: nil)
            }
        }
    }

    private func line(_ line: Subagents.Line) -> some View {
        let tone = line.asks ? Tone.attention : line.isOver || !isLive ? .neutral : .busy
        let state = line.asks ? "waits for you" : line.isOver ? "ended" : "running"
        return HStack(alignment: .firstTextBaseline, spacing: 10) {
            Dot(tone.mark).asLetter()
            VStack(alignment: .leading, spacing: 0) {
                Text(line.name).font(.subheadline).foregroundStyle(line.isOver ? .secondary : .primary)
                if !line.about.isEmpty { Text(line.about).quiet(lines: 2) }
            }
        }
        .padding(.leading, 16 * Double(min(line.depth, Self.deepest)))
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(joined("\(line.name): \(state)", line.about, by: ", "))
    }
}

private struct Summary: View {
    let session: Session
    let moment: Moment

    var body: some View {
        Part("Summary") {
            Text(session.summary).textSelection(.enabled)
            let notes = joined(
                moment.text(session.summaryAt), session.summarySource == .manual ? "on request" : nil,
                session.isSummaryOutdated ? "older than your last prompt" : nil)
            if !notes.isEmpty { Text(notes).quiet(lines: 3) }
            if let next = session.nextSummaryText(moment) { Text(next).quiet(lines: nil) }
        }
    }
}

private struct Repositories: View {
    let repos: [RepoLine]
    let now: Instant

    var body: some View {
        Part("Repositories") {
            ForEach(repos.indices, id: \.self) { index in
                if index > 0 { Divider() }
                repository(repos[index])
            }
        }
    }

    @ViewBuilder
    private func repository(_ line: RepoLine) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(line.name).font(.subheadline.weight(.semibold))
            let place = joined(line.repo, line.dir, line.branch, access(line.status?.status))
            if !place.isEmpty { Text(place).quiet(lines: 4).textSelection(.enabled) }
        }
        .faded(line.isFaded)
        let items = line.items()
        ForEach(items.indices, id: \.self) { at in
            switch items[at] {
            case .pull(let one): pull(one)
            case .tag(let one): tag(one)
            case .commit(let commit):
                if let checks = commit.checks {
                    Text("Checks of the last commit").quiet()
                    ChecksInFull(checks: checks, polledAt: commit.polledAt, now: now)
                }
            }
        }
    }

    private func access(_ status: String?) -> String? {
        switch status {
        case "not_pushed": "not pushed"
        case "no_access": "no access"
        case "token_failing": "token rejected"
        default: nil
        }
    }

    @ViewBuilder
    private func pull(_ pull: PullStatus) -> some View {
        Linked(kind: .pullRequest, link: pull.url) {
            if !pull.title.isEmpty { Text(pull.title).font(.subheadline) }
            Flow {
                PullBadge(pull: pull)
                if pull.isOpen {
                    switch pull.review {
                    case "approved": Badge("approved", .good, form: .outlined)
                    case "changes_requested": Badge("changes requested", .attention, form: .outlined)
                    case "review_required": Badge("review required", .neutral, form: .outlined)
                    default: EmptyView()
                    }
                    if pull.mergeable == "conflicting" { Badge("conflict", .bad, form: .outlined) }
                    if pull.mergeQueue > 0 {
                        Badge(
                            queueText(pull.mergeQueue, secondsLeft: pull.queueLeft(now: now)), .busy, form: .outlined)
                    }
                    if pull.isUnpushed { Badge("unpushed commits", .neutral, form: .outlined) }
                }
            }
        }
        if pull.isOpen, let checks = pull.checks {
            ChecksInFull(checks: checks, polledAt: pull.polledAt, now: now)
        }
    }

    @ViewBuilder
    private func tag(_ tag: TagStatus) -> some View {
        Linked(kind: .tag, link: tag.url) {
            Flow {
                Badge("Tag \(tag.name)", Tone(tag))
                if let access = access(tag.status) {
                    Text(access).quiet()
                } else if tag.checks == nil {
                    Text("no checks yet").quiet()
                }
            }
        }
        if let checks = tag.checks { ChecksInFull(checks: checks, polledAt: tag.polledAt, now: now) }
    }
}

/// Something with a page of its own. One that may not be opened shows all the same.
private struct Linked<Content: View>: View {
    let kind: LinkKind
    let link: String
    @ViewBuilder var content: Content
    @Environment(\.parts) private var parts

    var body: some View {
        if mayOpen(kind, link) {
            Button {
                parts?.links.open(kind, link)
            } label: {
                HStack(spacing: 8) {
                    column
                    Image(systemName: "arrow.up.right.square")
                        .foregroundStyle(.secondary)
                        .accessibilityHidden(true)
                }
                .frame(minHeight: 44)
                .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(.isLink)
            .accessibilityHint("Opens in the browser")
        } else {
            column.accessibilityElement(children: .combine)
        }
    }

    private var column: some View {
        VStack(alignment: .leading, spacing: 4) { content }
            .multilineTextAlignment(.leading)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// Each count, and the failed ones by their name, which open in the browser.
private struct ChecksInFull: View {
    let checks: Checks
    let polledAt: Instant?
    let now: Instant

    var body: some View {
        let counts = checks.counts
        if !counts.isEmpty {
            ChecksBar(checks: checks)
            let seconds = checks.secondsLeft(polledAt: polledAt, now: now)
            let late = seconds.flatMap { $0 <= 0 ? Texts.overdue(seconds: $0) : nil }
            let left = [late ?? checks.leftText(polledAt: polledAt, now: now)].compactMap { $0 }
            Text((counts + left).joined(separator: ", ")).quiet(lines: 3)
            ForEach(checks.failing.indices, id: \.self) { index in
                let failing = checks.failing[index]
                Linked(kind: .check, link: failing.url) {
                    Text("Failed: \(failing.name.isEmpty ? "a check" : failing.name)").font(.subheadline)
                }
            }
        }
    }
}

private struct Number: View {
    let name: String
    let number: String
    var color: Color?

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(number).font(.headline)
            HStack(spacing: 6) {
                if let color { Dot(color) }
                Text(name).quiet()
            }
        }
        .accessibilityElement(children: .combine)
    }
}

private struct WorkingTime: View {
    /// As many days as anyone reads here.
    private static let mostDays = 14

    let times: WorkTimes
    let days: [WorkDay]
    let moment: Moment

    var body: some View {
        Part("Working time") {
            Flow(spacing: 24, lineSpacing: 8) {
                Number(name: "Working", number: Texts.duration(seconds: times.worked), color: Tone.busy.mark)
                Number(
                    name: "Waiting for you", number: Texts.duration(seconds: times.waiting),
                    color: Tone.attention.mark)
                Number(name: "Idle", number: Texts.duration(seconds: times.idle), color: Tone.neutral.mark)
            }
            PartsBar(parts: [(.busy, times.worked), (.attention, times.waiting), (.neutral, times.idle)])
            // Of one day the total says the same.
            if days.count >= 2 {
                Divider()
                let today = LocalDate(moment.now, in: moment.zone)
                ForEach(days.prefix(Self.mostDays), id: \.day) { one in
                    VStack(alignment: .leading, spacing: 0) {
                        Text(Texts.day(one.day, today: today)).font(.subheadline)
                        Text(text(of: one.times)).quiet(lines: 3)
                    }
                    .accessibilityElement(children: .combine)
                }
            }
        }
    }

    private func text(of times: WorkTimes) -> String {
        "Working \(Texts.duration(seconds: times.worked)) · waiting \(Texts.duration(seconds: times.waiting))"
            + " · idle \(Texts.duration(seconds: times.idle))"
    }
}

private struct TokenUse: View {
    let tokens: Tokens
    /// Until when it is warm, or empty.
    let cache: String

    var body: some View {
        Part("Tokens") {
            let context = Texts.tokens(tokens.context)
            if tokens.window > 0 {
                let percent = Texts.percent(tokens.context, of: tokens.window)
                Text("\(context) of \(Texts.tokens(tokens.window)) tokens in the context (\(percent))")
                    .font(.subheadline)
                let tone = Tone(tokens)
                Meter(share: Double(tokens.context) / Double(tokens.window), tone: tone == .neutral ? .busy : tone)
            } else {
                Text("\(context) tokens in the context").font(.subheadline)
            }
            Text("Used so far, subagents included").quiet(lines: 2)
            Flow(spacing: 24, lineSpacing: 8) {
                Number(name: "Input", number: Texts.tokens(tokens.input))
                Number(name: "Cache writes", number: Texts.tokens(tokens.cacheWrite))
                Number(name: "Cache reads", number: Texts.tokens(tokens.cacheRead))
                Number(name: "Output", number: Texts.tokens(tokens.output))
            }
            if !cache.isEmpty { Text(cache).quiet(lines: nil) }
        }
    }
}

private struct About: View {
    let session: Session
    /// Since when there is something new, or was while the page is open.
    let news: Instant?
    let moment: Moment
    @Environment(\.attention) private var choices

    var body: some View {
        Part("About") {
            if session.isRenamed { fact("Original title", session.shownOriginalTitle) }
            fact("Project", session.project)
            fact("Machine", session.machine)
            fact("Account", session.account)
            fact("Category", session.categoryText)
            fact("Folder", session.cwd)
            fact("Agent", joined(Texts.agent(session.agent), session.agentVersion, by: " "))
            fact("Model", session.tokens.map(Texts.model))
            fact("Cannot be read", session.unreadableText)
            if let attention = session.attention {
                fact(Texts.level(choices, attention.level), choices.level(attention.level)?.about)
            }
            ForEach(session.switches, id: \.self) {
                fact(Texts.switchName(choices, $0), choices.theSwitch($0)?.about)
            }
            fact("Started", moment.text(session.startedAt))
            fact("Last activity", moment.text(session.lastEventAt))
            // It goes soon after the page opened, as that counts as a look. Its place stays, so that the timeline
            // below does not move.
            if let news {
                fact("News", Texts.unseen(news, now: moment.now, in: moment.zone))
                    .opacity(session.isUnseen ? 1 : 0)
                    .accessibilityHidden(!session.isUnseen)
            }
        }
    }

    @ViewBuilder
    private func fact(_ name: String, _ value: String?) -> some View {
        if let value, !value.isEmpty {
            VStack(alignment: .leading, spacing: 0) {
                Text(name).quiet()
                Text(value).font(.subheadline).textSelection(.enabled)
            }
            .accessibilityElement(children: .combine)
        }
    }
}

/// What comes after the last entry: more of them, or why there are none.
private struct TimelineEnd: View {
    let state: BoardState
    let open: OpenSession
    let desk: SessionDesk
    let moment: Moment

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            if let text { Text(text).quiet(lines: nil) }
            if state.isLive && open.timelineFailed {
                Button("Try again", action: desk.tryAgain)
            } else if state.isLive && open.timeline?.more.isEmpty == false && !open.isLoadingOlder {
                Button("Show older", action: desk.loadOlder)
            }
        }
        .buttonStyle(.bordered)
        .padding(.horizontal, 16)
        .padding(.vertical, 4)
        .padding(.bottom, 20)
    }

    private var text: String? {
        if open.timelineFailed && state.isLive { return "The timeline could not be loaded." }
        guard let timeline = open.timeline else {
            if !state.isLive { return "The timeline shows once \(state.collector?.name ?? "") answers." }
            return open.found == .unknown ? nil : "Loading…"
        }
        if open.isLoadingOlder { return "Loading…" }
        if timeline.isCut {
            return timeline.history.page.logStart.map {
                "The session is older than this: the log begins on \(moment.text($0))."
            } ?? "The session is older than this log."
        }
        return timeline.entries.isEmpty ? "Nothing is in the log yet." : nil
    }
}
