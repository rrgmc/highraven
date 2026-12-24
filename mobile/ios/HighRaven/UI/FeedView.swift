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
                    desk.loaded.feed?.rows(in: moment.zone, onlyNotices: onlyNotices) ?? []
                }
                // By the real clock, also of an old list: "Today" is no age.
                let today = LocalDate(fixedNow ?? .now, in: moment.zone)
                if rows.isEmpty {
                    NothingInFeed(shown: shown, desk: desk)
                } else {
                    list(rows, name: name, zone: moment.zone, today: today)
                }
            }
        }
        .task { await desk.follow { look.isAtTop(of: name) } }
    }

    private func list(_ newest: [Feed.Row], name: String, zone: TimeZone, today: LocalDate) -> some View {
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
                line(row, zone, today)
                    .task(id: row.id == mark ? more : nil) { if row.id == mark { desk.loadOlder() } }
            }
            FeedEnd(state: shown.state, desk: desk, name: collector.name).id("h:end")
        }
        .onChange(of: rows) { before, rows in
            // The list holds on to its first row. When that is gone, as a turn that ended is, the next one takes
            // its place.
            guard let top = shown.parts.look.tops[name], let first = before.firstIndex(where: { $0.id == top }),
                let place = rows.place(of: first, from: before)
            else { return }
            jump = Jump(row: rows[place].id, number: (jump?.number ?? 0) + 1)
        }
    }

    @ViewBuilder
    private func line(_ row: Feed.Row, _ zone: TimeZone, _ today: LocalDate) -> some View {
        switch row {
        case .day(let day, _):
            Text(Texts.day(day, today: today))
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.secondary)
                .accessibilityAddTraits(.isHeader)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 16)
                .padding(.vertical, 8)
                .background(Color.primary.opacity(0.08))
        case .entry(let entry, let worked):
            VStack(spacing: 0) {
                OpenButton(
                    target: SessionTarget(entry.sessionId, of: collector.fingerprint),
                    isSelected: entry.sessionId == shown.selected
                ) {
                    FeedLine(entry: entry, worked: worked, settings: settings, onlyNotices: onlyNotices, zone: zone)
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
    let entry: Activity
    let worked: Int?
    let settings: FeedSettings
    let onlyNotices: Bool
    let zone: TimeZone
    @Environment(\.dynamicTypeSize) private var size

    var body: some View {
        let isGuess = entry.isInferred && (onlyNotices || entry.kind == .state)
        let tone = onlyNotices ? Tone(noticeKind: entry.detail) : Tone(entry)
        // With the largest text sizes there is no room for the time beside the rest.
        let isLarge = size.isAccessibilitySize
        let layout =
            isLarge
            ? AnyLayout(VStackLayout(alignment: .leading, spacing: 4))
            : AnyLayout(HStackLayout(alignment: .firstTextBaseline, spacing: 10))
        layout {
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                Text(Texts.clock(entry.time, in: zone)).quiet().monospacedDigit()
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
                if !entry.longText.isEmpty { Text(entry.longText).quiet(lines: 3) }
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
        let text = onlyNotices ? NoticeText.state(kind: entry.detail) : Texts.feed(entry, worked: worked)
        if onlyNotices ? Notice.isForMe(kind: entry.detail) : entry.isForMe {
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
            case "pr_merged", "all_merged": .merged
            case "ready_to_merge": .good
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
