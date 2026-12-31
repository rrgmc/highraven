import Board
import Meaning
import SwiftUI

/// The sessions, in groups: the desktop's session list. Or only those of one group.
struct SessionsView: View {
    let state: BoardState
    let settings: SessionListSettings
    /// Of the list, for its place.
    let name: String
    let search: SessionSearch
    let look: BoardLook
    var selected: String?
    var inside: GroupPlace?
    let change: ((inout SessionListSettings) -> Void) -> Void
    /// Opens the form.
    let edit: () -> Void
    @Environment(\.parts) private var parts
    @State private var touch = Touch()
    @State private var newest = Memo<Key, SessionList>()
    @State private var held = Held<SessionList>()

    private struct Key: Equatable {
        var data: BoardData
        var settings: SessionListSettings
        var search: SessionSearch
        var inside: GroupPlace?
        var now: Instant?
    }

    var body: some View {
        AtMoment(state: state) { moment in
            let newest = newest(
                // Only with an age in the filter, or in the order of the time left, does a minute move a session.
                Key(
                    data: state.data, settings: settings, search: search, inside: inside,
                    now: settings.goesByTime ? moment.now : nil)
            ) {
                SessionList(
                    sessions, categories: state.data.categories, attention: state.data.attention,
                    looks: state.data.looks ?? PillLooks(), settings: settings, now: moment.now, search: search)
            }
            let shown = held.take(newest, isHeld: touch.isOn)
            let layouts = parts?.layouts.layouts ?? SessionLayouts()
            KeptScroll(name: name, look: look, touch: touch) {
                if shown.rows.isEmpty {
                    nothing.id("h:none")
                } else {
                    if isWithoutArchived { ArchivedMissing().id("h:archived") }
                    SessionRows(
                        rows: shown.rows,
                        look: ListLook(
                            layouts.used(settings.layout).look, rows: layouts.rows, group: settings.group,
                            hasSeveralAccounts: state.data.accounts.areSeveral),
                        order: settings.order, hasIcons: settings.groupIcons, moment: moment, isLive: state.isLive,
                        notices: state.notices, selected: selected, change: change, foldAll: { foldAll($0, now: moment.now) })
                }
            }
        }
        .task(id: settings.archived) {
            if settings.archived { await parts?.board.keepArchived() }
        }
    }

    private var sessions: [Session] { state.sessions(for: settings, inside: inside) }

    private var isWithoutArchived: Bool { settings.archived && state.data.archived == nil }

    private func foldAll(_ isFolded: Bool, now: Instant) {
        // The rows are not told of each change of the board.
        let state = parts?.board.state ?? state
        change { settings in
            // Those inside of a folded one too.
            settings.collapse(all: [])
            if !isFolded { return }
            let rows = SessionList(
                state.sessions(for: settings, inside: inside), categories: state.data.categories,
                attention: state.data.attention, settings: settings, now: now
            ).rows
            settings.collapse(all: rows.compactMap { if case .group(let group) = $0 { group.path } else { nil } })
        }
    }

    private var nothing: some View {
        let hasAny = !sessions.isEmpty
        let missing = hasAny ? state.missingCategories(settings.filter) : []
        var title = "No sessions"
        var texts = ["The filter of this view lets no session through."]
        if !hasAny {
            texts = ["They show here as soon as an agent starts one."]
        } else if !search.isEmpty {
            title = "No session has “\(search.text)”"
            texts = ["Searched in the sessions that this view shows."]
        }
        texts += missing
        if isWithoutArchived { texts.append(ArchivedMissing.text) }
        return VStack(alignment: .leading, spacing: 0) {
            EmptyList(title: title, texts: texts)
            if hasAny && search.isEmpty {
                ChangeFilter(edit: edit)
            }
        }
    }
}

/// Is drawn again only when something in it is another one, and then only the rows that are.
private struct SessionRows: View, Equatable {
    /// The groups already say where a row is, so on a phone they take little of its width.
    private static var indent: Double { 6 }

    let rows: [SessionList.Row]
    let look: ListLook
    let order: SessionOrder
    let hasIcons: Bool
    let moment: Moment
    let isLive: Bool
    let notices: NoticeMarks
    let selected: String?
    // These do the same whenever they were made.
    let change: ((inout SessionListSettings) -> Void) -> Void
    let foldAll: (Bool) -> Void
    @Environment(\.dynamicTypeSize) private var size
    @State private var widest = WidestNumbers()

    nonisolated static func == (one: Self, other: Self) -> Bool {
        one.rows == other.rows && one.look == other.look && one.order == other.order && one.hasIcons == other.hasIcons
            && one.moment == other.moment && one.isLive == other.isLive && one.notices == other.notices && one.selected == other.selected
    }

    var body: some View {
        let _ = drawn("list")
        let grounds = rows.grounds(look.rows, order: order)
        let look = widest.measured(look, for: rows, moment: moment, size: size)
        ForEach(rows, id: \.key) { row in
            VStack(spacing: 0) {
                switch row {
                case .group(let group):
                    GroupHeader(row: group, hasIcon: hasIcons) {
                        change { $0.setCollapsed(group.path, !group.isCollapsed) }
                    } pin: {
                        change { $0.setPinned(group.path, !group.isPinned) }
                    } foldAll: {
                        foldAll($0)
                    }
                case .session(let session, _):
                    SessionLine(
                        session: session, look: look, moment: moment, notice: notices.of(session.id, now: moment.now),
                        isSelected: session.id == selected, ground: grounds[session.id],
                        fading: look.rows.highlight == .fades
                            ? Fading(since: session.lastEventAt, still: isLive ? nil : moment.now) : nil)
                }
                Divider()
            }
            .padding(.leading, Self.indent * Double(row.depth))
        }
    }
}

private struct SessionLine: View, Equatable {
    let session: Session
    let look: ListLook
    let moment: Moment
    let notice: Notice?
    let isSelected: Bool
    let ground: RowGround?
    let fading: Fading?

    var body: some View {
        SessionButton(session: session, isSelected: isSelected, ground: ground, fading: fading) {
            SessionRow(session: session, list: look, moment: moment, notice: notice)
        }
    }
}

extension BoardState {
    /// Why a filter may let nothing through: categories go by name, and another collector can have others.
    func missingCategories(_ filter: SessionFilter) -> [String] {
        let missing = data.categories.missing(from: filter)
        if missing.isEmpty { return [] }
        let what = missing.count == 1 ? "no category" : "none of the categories"
        return ["\(collector?.name ?? "") has \(what) “\(missing.joined(separator: "”, “"))”."]
    }
}

extension SessionList.Row {
    /// A session's ID can be any text, so also what a group has.
    fileprivate var key: String {
        switch self {
        case .group: "g:" + id
        case .session: "s:" + id
        }
    }
}

struct ArchivedMissing: View {
    static let text = "The hidden sessions are not loaded yet."

    var body: some View {
        Text(Self.text).quiet(lines: nil).padding(.horizontal, 16).padding(.vertical, 8)
    }
}

/// A long press has what the desktop has in a group's menu.
private struct GroupHeader: View {
    let row: SessionList.GroupRow
    /// That of its pill. A level of attention always has its own.
    let hasIcon: Bool
    let fold: () -> Void
    let pin: () -> Void
    let foldAll: (Bool) -> Void
    @Environment(\.dynamicTypeSize) private var size
    @Environment(\.colorScheme) private var scheme

    var body: some View {
        FoldRow(isUnfolded: !row.isCollapsed, fold: fold) {
            if let color = RGB(text: row.color) { Dot(Color(color)) }
            if !row.icon.isEmpty { ChoiceIcon(row.icon, size: 16) }
            if hasIcon, let field = PillField(row.level), !row.value.isEmpty {
                FieldIcon(field, row.value, size: 16, ground: .screen(isDark: scheme == .dark))
            }
            if row.isPinned {
                Image(systemName: "pin.fill")
                    .font(.footnote)
                    .foregroundStyle(.secondary)
                    .accessibilityLabel("Pinned")
            }
            // With the largest text sizes there is no room for both side by side.
            let isLarge = size.isAccessibilitySize
            let layout = isLarge ? AnyLayout(VStackLayout(alignment: .leading)) : AnyLayout(HStackLayout())
            layout {
                Text(row.label)
                    .font(.headline)
                    .accessibilityLabel(row.fullLabel)
                    .atMost(2)
                    .multilineTextAlignment(.leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                VStack(alignment: isLarge ? .leading : .trailing, spacing: 2) {
                    if row.needsInput > 0 {
                        // Pale while all of them are guesses.
                        Badge(
                            counted(row.needsInput, "needs input", "need input"), .attention,
                            form: row.surelyNeedsMe > 0 ? .solid : .filled)
                    }
                    if row.stuck > 0 { Badge("\(row.stuck) possibly stuck", .neutral) }
                }
            }
            Text("\(row.count)")
                .font(.headline)
                .foregroundStyle(.secondary)
                .accessibilityLabel(counted(row.count, "session", "sessions"))
        }
        .background(Color.headingBand)
        .contextMenu {
            Button(row.isPinned ? "Unpin" : "Pin to top", systemImage: row.isPinned ? "pin.slash" : "pin", action: pin)
            Button("Fold all groups", systemImage: "chevron.right") { foldAll(true) }
            Button("Unfold all groups", systemImage: "chevron.down") { foldAll(false) }
        }
    }
}
