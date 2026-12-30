import Board
import Meaning
import SwiftUI

/// What happened in all sessions, or the notices alone: the desktop's Activity and Notifications.
struct FeedView: View {
    let shown: ShownView
    let settings: FeedSettings
    let onlyNotices: Bool

    /// Of its list, for the place in it.
    static func name(_ view: String, _ desk: FeedDesk) -> String {
        "view:\(view) \(desk.collector.text) \(desk.query.filter.hashValue)"
    }

    var body: some View {
        if let collector = shown.state.collector {
            let desk = shown.parts.feeds.desk(
                of: collector.fingerprint, FeedQuery(filter: settings.filter, onlyNotices: onlyNotices))
            // Another list begins at its top, and the same one where it was.
            FeedList(shown: shown, settings: settings, desk: desk, collector: collector).id(ObjectIdentifier(desk))
        }
    }
}

private struct FeedList: View {
    /// So many rows before the end, the next page is asked for.
    private static let ahead = 30

    let shown: ShownView
    let settings: FeedSettings
    let desk: FeedDesk
    let collector: ShownCollector
    @State private var touch = Touch()
    @State private var newest = Memo<Key, [Feed.Row]>()
    @State private var held = Held<[Feed.Row]>()
    @State private var jump: Jump?
    @Environment(\.fixedNow) private var fixedNow

    private struct Key: Equatable {
        var feed: Feed?
        var zone: TimeZone
    }

    private var onlyNotices: Bool { desk.query.onlyNotices }

    var body: some View {
        let (name, look) = (FeedView.name(shown.view.id, desk), shown.parts.look)
        VStack(spacing: 0) {
            if !shown.search.isEmpty { Remark("The search does not reach this list. It shows everything.") }
            AtMoment(state: shown.state) { moment in
                let rows = newest(Key(feed: desk.loaded.feed, zone: moment.zone)) {
                    let feed = desk.loaded.feed
                    return (onlyNotices ? feed?.notices(in: moment.zone) : feed?.rows(in: moment.zone)) ?? []
                }
                // By the real clock, also of an old list: what happened does not change any more.
                let now = Moment(now: fixedNow ?? .now, zone: moment.zone)
                if rows.isEmpty {
                    NothingInFeed(shown: shown, desk: desk)
                } else {
                    list(rows, name: name, now)
                }
            }
        }
        .task { await desk.follow { look.isAtTop(of: name) } }
    }

    private func list(_ newest: [Feed.Row], name: String, _ now: Moment) -> some View {
        // Nothing moves under a finger, but what is older comes in below, or a long scroll would stop at each
        // page.
        let rows = held.take(newest, isHeld: touch.isOn) { newest.goesOn(from: $0) }
        let mark = rows.dropLast(Self.ahead).last?.id
        let more = desk.loaded.feed?.more
        return KeptScroll(name: name, look: shown.parts.look, touch: touch, jump: jump) {
            // Without a connection the line at the top says it.
            if desk.loaded.failed == .newest && shown.state.isLive {
                TryAgain("This may be out of date: \(collector.name) did not say what is new.", desk.tryAgain)
                    .id("h:failed")
            }
            ForEach(rows) { row in
                line(row, now)
                    .task(id: row.id == mark ? more : nil) { if row.id == mark { desk.loadOlder() } }
            }
            FeedEnd(state: shown.state, desk: desk, name: collector.name).id("h:end")
        }
        .onChange(of: rows) { before, rows in
            // The list holds on to its first row. When that is gone, as finished steps that go on are, the next one takes
            // its place.
            guard let top = shown.parts.look.tops[name], let first = before.firstIndex(where: { $0.id == top }),
                let place = rows.place(of: first, from: before)
            else { return }
            jump = Jump(row: rows[place].id, number: (jump?.number ?? 0) + 1)
        }
    }

    @ViewBuilder
    private func line(_ row: Feed.Row, _ now: Moment) -> some View {
        switch row {
        case .day(let day, _):
            Text(Texts.day(day, today: LocalDate(now.now, in: now.zone)))
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.secondary)
                .accessibilityAddTraits(.isHeader)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 16)
                .padding(.vertical, 8)
                .background(Color.headingBand)
        case .entry(let one):
            let entry = one.entry
            VStack(spacing: 0) {
                OpenButton(
                    target: SessionTarget(entry.sessionId, of: collector.fingerprint),
                    isSelected: entry.sessionId == shown.selected
                ) {
                    FeedLine(
                        line: one,
                        // As a text, so that a line is drawn again only when its own changes.
                        time: onlyNotices
                            ? Texts.noticeTime(entry.time, now: now.now, in: now.zone)
                            : Texts.clock(entry.time, in: now.zone),
                        settings: settings, onlyNotices: onlyNotices, zone: now.zone)
                }
                Divider()
            }
        }
    }
}

/// Opens the details of a session, which need no more than its ID: the board has no archived one, and none
/// that is gone.
struct OpenButton<Content: View>: View {
    let target: SessionTarget
    var isSelected = false
    @ViewBuilder var content: Content
    @Environment(\.parts) private var parts

    var body: some View {
        Button {
            parts?.open(target)
        } label: {
            content.frame(maxWidth: .infinity, alignment: .leading).contentShape(.rect)
        }
        .buttonStyle(Tappable(isSelected: isSelected))
        .accessibilityAddTraits(isSelected ? .isSelected : [])
        .accessibilityHint("Opens the details")
    }
}

/// What the desktop's line has, below each other.
private struct FeedLine: View {
    let line: Feed.Line
    let time: String
    let settings: FeedSettings
    let onlyNotices: Bool
    let zone: TimeZone

    var body: some View {
        let _ = drawn("feed line")
        let entry = line.entry
        let isGuess = entry.isInferred && (onlyNotices || line.isForMe)
        let tone = onlyNotices ? Tone(noticeKind: entry.detail) : Tone(entry)
        Beside(alignment: .firstTextBaseline, spacing: 10) {
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                ZStack(alignment: .leading) {
                    // The widest of what `Texts.noticeTime` says, so that the titles line up.
                    if onlyNotices { Text("59 min").quiet().monospacedDigit().hidden() }
                    Text(time).quiet().monospacedDigit()
                }
                Dot(tone.mark, isOutline: isGuess).asLetter()
            }
            VStack(alignment: .leading, spacing: 3) {
                Text(entry.title.isEmpty ? "(no title)" : entry.title)
                    .font(.subheadline.weight(.semibold))
                    .atMost(2)
                Flow {
                    state(tone, isGuess)
                    let place = entry.place(settings.columns)
                    if !place.isEmpty { Text(place).quiet() }
                }
                let more = entry.longText(in: zone)
                if !more.isEmpty { Text(more).quiet(lines: 3) }
            }
        }
        .multilineTextAlignment(.leading)
        .frame(minHeight: 28)
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
    }

    /// Only what asks for me is in a badge, so that it stands out.
    @ViewBuilder
    private func state(_ tone: Tone, _ isGuess: Bool) -> some View {
        let text = Texts.feed(line, in: zone)
        if onlyNotices ? Notice.isForMe(kind: line.entry.detail) : line.isForMe {
            Badge(text, tone, form: isGuess ? .broken : .filled, spoken: isGuess ? "\(text), a guess" : nil)
        } else {
            Text(text).font(.subheadline)
        }
    }
}

extension Activity {
    /// The project without its owner, as on the desktop, and what else a line should say.
    func place(_ columns: [GroupLevel]) -> String {
        joined(
            project.withoutOwner, columns.contains(.machine) ? machine : nil,
            columns.contains(.account) ? account : nil)
    }
}

extension String {
    /// Of a project: who owns it says little from line to line.
    var withoutOwner: String { split(separator: "/", omittingEmptySubsequences: false).last.map(String.init) ?? self }
}

extension Tone {
    /// Of a line among the notifications.
    init(noticeKind: String) {
        self =
            switch noticeKind {
            case "needs_input", "may_need_input", "stuck": .attention
            case "error", "ci_failed", "pr_blocked": .bad
            case "pr_merged", "all_merged", "pushed": .merged
            case "ready_to_merge", "tag_passed": .good
            default: .neutral
            }
    }
}

/// Asks for the next page while it shows, whenever that could have come to something else.
private struct WantsOlder: ViewModifier {
    let state: BoardState
    let desk: FeedDesk

    private struct Key: Hashable {
        var more: String?
        var isLive: Bool
        var failed: LoadedFeed.Part?
    }

    func body(content: Content) -> some View {
        let loaded = desk.loaded
        content.task(id: Key(more: loaded.feed?.more, isLive: state.isLive, failed: loaded.failed)) {
            desk.loadOlder()
        }
    }
}

/// What comes after the last row, or why nothing does.
private struct FeedEnd: View {
    let state: BoardState
    let desk: FeedDesk
    let name: String

    var body: some View {
        VStack(spacing: 0) {
            if desk.loaded.failed == .older && state.isLive {
                TryAgain("What is older could not be loaded.", desk.tryAgain)
            } else if let text {
                Remark(text)
            }
        }
        .frame(maxWidth: .infinity, minHeight: 1)
        .padding(.bottom, 16)
        .modifier(WantsOlder(state: state, desk: desk))
    }

    private var text: String? {
        guard let feed = desk.loaded.feed else { return nil }
        if feed.more.isEmpty {
            return feed.logStart.map { "The log begins on \(Texts.shortDay(LocalDate($0, in: zone)))." }
        }
        if feed.isFull { return "The list ends here. With a filter it reaches further back." }
        return state.isLive ? "Loading…" : "What is older shows once \(name) answers."
    }

    @Environment(\.timeZone) private var zone
}

/// Before there is anything to show, and why there is nothing.
private struct NothingInFeed: View {
    let shown: ShownView
    let desk: FeedDesk

    var body: some View {
        let (state, loaded, filter) = (shown.state, desk.loaded, desk.query.filter)
        let name = state.collector?.name ?? ""
        let isOver = loaded.feed.map { $0.more.isEmpty || $0.isFull } ?? false
        let hasFailed = loaded.failed != nil && state.isLive
        let isFiltered = isOver && filter != SessionFilter()
        ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                if hasFailed {
                    EmptyList(title: "\(name) did not say what happened.")
                    Button("Try again", action: desk.tryAgain).buttonStyle(.bordered).padding(.horizontal, 16)
                } else if !isOver {
                    EmptyList(title: state.isLive ? "Loading…" : "This list shows once \(name) answers.")
                } else if isFiltered {
                    EmptyList(
                        title: "Nothing to show",
                        texts: ["The filter of this view lets nothing through."] + state.missingCategories(filter))
                    ChangeFilter(edit: shown.openForm)
                } else {
                    EmptyList(title: desk.query.onlyNotices ? "No notifications yet" : "Nothing happened yet")
                }
            }
        }
        // All that was loaded can be without a line of its own.
        .modifier(WantsOlder(state: state, desk: desk))
    }
}

#if DEBUG
    #Preview("Activity") { Sample.activity.view }

    #Preview("Notifications") { Sample.notifications.view }
#endif
