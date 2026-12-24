import Board
import Meaning
import SwiftUI

/// The sessions, in groups: the desktop's session list.
struct SessionsView: View {
    let state: BoardState
    let settings: SessionListSettings
    /// Of the list, for its place.
    let name: String
    let search: SessionSearch
    let look: BoardLook
    var selected: String?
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
        var now: Instant?
    }

    /// The groups already say where a row is, so on a phone they take little of its width.
    private static var indent: Double { 6 }

    var body: some View {
        AtMoment(state: state) { moment in
            let newest = newest(
                // Only with an age in the filter, or in the order of the time left, does a minute move a session.
                Key(data: state.data, settings: settings, search: search, now: settings.goesByTime ? moment.now : nil)
            ) {
                SessionList(
                    sessions, categories: state.data.categories, settings: settings, now: moment.now, search: search)
            }
            let shown = held.take(newest, isHeld: touch.isOn)
            KeptScroll(name: name, look: look, touch: touch) {
                if shown.rows.isEmpty {
                    nothing.id("h:none")
                } else {
                    if isWithoutArchived { ArchivedMissing().id("h:archived") }
                    ForEach(shown.rows, id: \.key) { row in
                        VStack(spacing: 0) {
                            line(row, moment)
                            Divider()
                        }
                        .padding(.leading, Self.indent * Double(row.depth))
                    }
                }
            }
        }
        .task(id: settings.archived) {
            if settings.archived { await parts?.board.keepArchived() }
        }
    }

    @ViewBuilder
    private func line(_ row: SessionList.Row, _ moment: Moment) -> some View {
        switch row {
        case .group(let group):
            GroupHeader(row: group) {
                change { $0.setCollapsed(group.path, !group.isCollapsed) }
            } pin: {
                change { $0.setPinned(group.path, !group.isPinned) }
            } foldAll: { isFolded in
                foldAll(isFolded, now: moment.now)
            }
        case .session(let session, _):
            SessionButton(session: session, isSelected: session.id == selected) {
                SessionRow(session: session, settings: settings, moment: moment)
            }
        }
    }

    private var sessions: [Session] { state.sessions(for: settings) }

    private var isWithoutArchived: Bool { settings.archived && state.data.archived == nil }

    private func foldAll(_ isFolded: Bool, now: Instant) {
        // Those inside of a folded one too.
        var open = settings
        open.collapse(all: [])
        let rows = SessionList(sessions, categories: state.data.categories, settings: open, now: now).rows
        let paths = rows.compactMap { if case .group(let group) = $0 { group.path } else { nil } }
        change { $0.collapse(all: isFolded ? paths : []) }
    }

    private var nothing: some View {
        let hasAny = !sessions.isEmpty
        let missing = hasAny ? state.missingCategories(settings.filter) : []
        var title = "No sessions"
        var texts = ["The filter and the switches of this view let no session through."]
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

private struct ArchivedMissing: View {
    static let text = "The archived sessions are not loaded yet."

    var body: some View {
        Text(Self.text).quiet(lines: nil).padding(.horizontal, 16).padding(.vertical, 8)
    }
}

/// A long press has what the desktop has in a group's menu.
private struct GroupHeader: View {
    let row: SessionList.GroupRow
    let fold: () -> Void
    let pin: () -> Void
    let foldAll: (Bool) -> Void
    @Environment(\.dynamicTypeSize) private var size

    var body: some View {
        FoldRow(isUnfolded: !row.isCollapsed, fold: fold) {
            if let colour = RGB(text: row.colour) { Dot(Color(colour)) }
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
                    .atMost(2)
                    .multilineTextAlignment(.leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                VStack(alignment: isLarge ? .leading : .trailing, spacing: 2) {
                    if row.needsInput > 0 { Badge(counted(row.needsInput, "needs input", "need input"), .attention) }
                    if row.stuck > 0 { Badge("\(row.stuck) possibly stuck", .neutral) }
                }
            }
            Text("\(row.count)")
                .font(.headline)
                .foregroundStyle(.secondary)
                .accessibilityLabel(counted(row.count, "session", "sessions"))
        }
        .background(Color.primary.opacity(0.08))
        .contextMenu {
            Button(row.isPinned ? "Unpin" : "Pin to top", systemImage: row.isPinned ? "pin.slash" : "pin", action: pin)
            Button("Fold all groups", systemImage: "chevron.right") { foldAll(true) }
            Button("Unfold all groups", systemImage: "chevron.down") { foldAll(false) }
        }
    }
}
