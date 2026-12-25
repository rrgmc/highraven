import Board
import Meaning
import SwiftUI

/// The layout of a tablet that stands beside the desk: up to three columns, each with one of my
/// views, and the details of a session over them (docs/mobile.md, "Tablet: board").
///
/// It stands there all day, so nothing here moves by itself, and nothing is drawn again without a change.
struct BoardLayout: View {
    let parts: BoardParts
    let actions: ShellActions
    /// Of the window.
    let width: Double
    /// Of a column. It grows with the text, so a large one leaves fewer columns, not fewer words.
    @ScaledMetric(relativeTo: .body) private var least = 300.0

    var body: some View {
        let choice = parts.settings.board
        let columns = choice.columns(of: parts.views.views)
        let count = min(columns.count, max(1, Int(width / max(300, least))))
        let most = columns.count - count
        let first = min(parts.look.column, most)
        let isOpen = parts.desk.open != nil
        DetailsDrawer(parts: parts, actions: actions, width: width) {
            // For its bar alone: nothing opens in it.
            NavigationStack {
                VStack(spacing: 0) {
                    BoardNotice(parts: parts, actions: actions)
                    HStack(spacing: 0) {
                        // Only these exist: one that is not seen does no work.
                        ForEach(columns[first..<first + count], id: \.self) { id in
                            BoardColumn(parts: parts, id: id, place: columns.firstIndex(of: id) ?? 0)
                                .overlay(alignment: .trailing) {
                                    if id != columns[first + count - 1] {
                                        Color(.separator).frame(width: 1).ignoresSafeArea(edges: .bottom)
                                    }
                                }
                                .transition(.opacity)
                        }
                    }
                    .background {
                        if most > 0 && !isOpen { SwipeWatch { turn(to: first + $0, most) } }
                    }
                }
                .modifier(BoardBar(parts: parts, actions: actions, first: first, most: most) { turn(to: $0, most) })
            }
        }
        .keepsScreenOn(choice.keepsScreenOn)
        .onDisappear { parts.look.showsBoardSettings = false }
    }

    private func turn(to column: Int, _ most: Int) {
        withAnimation { parts.look.column = min(max(0, column), most) }
    }
}

/// The system's bar, as in browse, so that a button looks the same in both. A modifier, so that a change of what
/// the bar says draws none of the columns.
private struct BoardBar: ViewModifier {
    let parts: BoardParts
    let actions: ShellActions
    let first: Int
    /// The last column that can be the first one here. 0 when all of them fit.
    let most: Int
    let turn: (Int) -> Void

    func body(content: Content) -> some View {
        content
            .navigationTitle(parts.board.state.collector?.name ?? "")
            .navigationBarTitleDisplayMode(.inline)
            // No list is right below it, which would show it when scrolled.
            .toolbarBackground(.visible, for: .navigationBar)
            .overlay(alignment: .topTrailing) { BoardSettingsPlace(parts: parts) }
            .toolbar {
                PauseButton(parts: parts, actions: actions)
                if most > 0 {
                    // For who cannot swipe, and to say that there are more.
                    ToolbarItemGroup(placement: .primaryAction) {
                        Button("Earlier columns", systemImage: "chevron.backward") { turn(first - 1) }
                            .disabled(first == 0)
                        Button("More columns", systemImage: "chevron.forward") { turn(first + 1) }
                            .disabled(first == most)
                    }
                }
                ToolbarItem(placement: .primaryAction) {
                    Button("Board settings", systemImage: "gearshape") { parts.look.showsBoardSettings = true }
                }
                WindowButtons(parts: parts, actions: actions)
            }
    }
}

/// Leads from browse and from the phone's layout to the board, and back.
struct BoardToggle: View {
    let parts: BoardParts

    var body: some View {
        Toggle("Board", systemImage: "rectangle.split.3x1", isOn: isOn)
            .toggleStyle(.button)
            .accessibilityHint("Shows up to three views beside each other")
    }

    private var isOn: Binding<Bool> {
        Binding {
            parts.settings.board.isOn
        } set: { isOn in
            parts.changeBoard { $0.isOn = isOn }
        }
    }
}

/// Where the settings open: below their button. Not from the button itself, as the system ends the app when a
/// page opens from one that is not in the bar, such as before the bar is there.
private struct BoardSettingsPlace: View {
    /// To about the middle of the button, over the two after it. It differs a little between the systems.
    private static let end = 150.0

    let parts: BoardParts

    var body: some View {
        @Bindable var look = parts.look
        Color.clear.frame(width: 1, height: 1)
            .popover(isPresented: $look.showsBoardSettings, arrowEdge: .top) {
                BoardSettings(keepsScreenOn: parts.settings.board.keepsScreenOn) { isOn in
                    parts.changeBoard { $0.keepsScreenOn = isOn }
                }
            }
            .padding(.trailing, Self.end)
            .accessibilityHidden(true)
    }
}

struct BoardSettings: View {
    let keepsScreenOn: Bool
    let change: (Bool) -> Void

    var body: some View {
        ViewThatFits(in: .vertical) {
            content
            ScrollView { content }
        }
        .frame(width: 360)
        .presentationCompactAdaptation(.popover)
    }

    private var content: some View {
        VStack(alignment: .leading, spacing: 12) {
            Toggle("Keep the screen on", isOn: Binding(get: { keepsScreenOn }, set: { change($0) }))
            Text(
                "Only while the board shows and High Raven is in front. This costs charge: an old iPad can lose it "
                    + "even on its charger. A darker screen helps."
            )
            .font(.subheadline)
            .foregroundStyle(.secondary)
            .fixedSize(horizontal: false, vertical: true)
        }
        .padding(20)
    }
}

/// What stands between the board and the collector, large enough to be seen from the desk.
private struct BoardNotice: View {
    let parts: BoardParts
    let actions: ShellActions

    var body: some View {
        let state = parts.board.state
        LinkBanner(state: state, name: state.collector?.name ?? "", actions: actions, isLarge: state.isOld)
    }
}

extension BoardState {
    /// What shows may not be so any more. The first moment of a connection says nothing yet.
    var isOld: Bool {
        switch link {
        case .connected, .closed, .trying(_, nil): false
        default: true
        }
    }
}

private struct BoardColumn: View {
    /// No text here changes more often than each minute, and an age that is late by one is good enough from
    /// the desk.
    private static let step = 60.0

    let parts: BoardParts
    /// Of the view.
    let id: String
    let place: Int

    var body: some View {
        let _ = drawn("column \(place)")
        let state = parts.board.state
        VStack(spacing: 0) {
            ColumnHeader(parts: parts, id: id, place: place)
            // Without the search, whose field is not here: what it leaves out would be missed.
            ViewOnBoard(
                state: state, view: parts.views.views[id], parts: parts, selected: parts.desk.selected(in: state)
            )
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .frame(maxWidth: .infinity)
        // From afar, an old copy has no colours.
        .grayscale(state.isOld ? 1 : 0)
        .environment(\.momentStep, Self.step)
        // VoiceOver reads one column after the other, not across them.
        .accessibilityElement(children: .contain)
    }
}

/// Says what the column shows, and chooses it.
private struct ColumnHeader: View {
    let parts: BoardParts
    /// Of the view.
    let id: String
    let place: Int

    var body: some View {
        let views = parts.views.views
        let choice = parts.settings.board
        let view = views[id]
        let title = view?.shownName ?? ""
        Menu {
            Picker("This column shows", selection: shown) {
                ForEach(views.views) { Label($0.shownName, systemImage: $0.symbol).tag($0.id) }
            }
            .pickerStyle(.inline)
            if let view, let type = view.knownType {
                Button(type.formTitle, systemImage: ViewFormButton.symbol) { parts.viewDesk.openForm(view.id) }
                ViewLayoutPicker(view: view, parts: parts)
            }
            Section {
                if choice.next(of: views) != nil {
                    Button("Add a column", systemImage: "plus") { change { $0.addColumn(of: views) } }
                }
                if choice.columns(of: views).count > 1 {
                    Button("Remove this column", systemImage: "minus") {
                        change { $0.removeColumn(at: place, of: views) }
                    }
                }
            }
        } label: {
            HStack(spacing: 8) {
                if let view { Image(systemName: view.symbol).foregroundStyle(.secondary) }
                Text(title).lineLimit(1)
                Image(systemName: "chevron.down").font(.footnote.weight(.semibold)).foregroundStyle(.secondary)
            }
            .font(.title3.weight(.semibold))
            .padding(.vertical, 6)
            .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            .padding(.horizontal, 16)
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .accessibilityLabel(title)
        .accessibilityHint("Chooses what this column shows")
        .accessibilityAddTraits(.isHeader)
        .background(Color(.secondarySystemBackground))
        .overlay(alignment: .bottom) { Divider() }
    }

    private var shown: Binding<String> {
        Binding {
            id
        } set: { chosen in
            change { $0.show(chosen, at: place, of: parts.views.views) }
        }
    }

    private func change(_ how: (inout BoardChoice) -> Void) { withAnimation { parts.changeBoard(how) } }
}
