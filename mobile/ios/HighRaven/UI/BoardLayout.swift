import Board
import Meaning
import SwiftUI

/// The layout of a tablet that stands beside the desk: up to three columns, each with Now or one of my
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
    @ScaledMetric(relativeTo: .body) private var detailsWidth = 560.0

    var body: some View {
        let choice = parts.settings.board
        let columns = choice.columns(of: parts.views.views)
        let count = min(columns.count, max(1, Int(width / max(300, least))))
        let most = columns.count - count
        let first = min(parts.look.column, most)
        let isOpen = parts.desk.open != nil
        ZStack(alignment: .trailing) {
            VStack(spacing: 0) {
                BoardBar(parts: parts, actions: actions, first: first, most: most) { turn(to: $0, most) }
                BoardNotice(parts: parts, actions: actions)
                HStack(spacing: 0) {
                    // Only these exist: one that is not seen does no work.
                    ForEach(columns[first..<first + count], id: \.self) { content in
                        BoardColumn(parts: parts, content: content, place: columns.firstIndex(of: content) ?? 0)
                            .overlay(alignment: .trailing) {
                                if content != columns[first + count - 1] {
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
            .saysChanges(isOpen ? nil : parts)
            .accessibilityHidden(isOpen)
            details(isOpen)
        }
        .animation(.easeOut(duration: 0.25), value: isOpen)
        .keepsScreenOn(choice.keepsScreenOn)
        .onDisappear { parts.look.showsBoardSettings = false }
    }

    private func turn(to column: Int, _ most: Int) {
        withAnimation { parts.look.column = min(max(0, column), most) }
    }

    /// No sheet of the system: the pages of a session's menu, pairing and what a link asks could not open
    /// over one.
    @ViewBuilder
    private func details(_ isOpen: Bool) -> some View {
        if isOpen {
            Color.black.opacity(0.35)
                .ignoresSafeArea()
                .onTapGesture(perform: parts.desk.close)
                .accessibilityHidden(true)
                .transition(.opacity)
            NavigationStack {
                SessionPage(parts: parts, actions: actions, hasBanner: true)
                    .saysChanges(parts)
                    .navigationTitle("Session")
                    .navigationBarTitleDisplayMode(.inline)
                    .toolbar {
                        ToolbarItem(placement: .cancellationAction) {
                            Button("Close", action: parts.desk.close).keyboardShortcut(.cancelAction)
                        }
                    }
            }
            .frame(width: min(detailsWidth, width))
            .accessibilityAction(.escape, parts.desk.close)
            .transition(.move(edge: .trailing))
        }
    }
}

extension View {
    /// From iPadOS 26 on, a window that does not fill the screen has its controls in this corner.
    @ViewBuilder
    fileprivate func besideWindowControls() -> some View {
        if #available(iOS 26, *) { containerCornerOffset(.leading, sizeToFit: true) } else { self }
    }
}

/// Low, as the height is for the sessions.
private struct BoardBar: View {
    let parts: BoardParts
    let actions: ShellActions
    let first: Int
    /// The last column that can be the first one here. 0 when all of them fit.
    let most: Int
    let turn: (Int) -> Void

    var body: some View {
        @Bindable var look = parts.look
        HStack(spacing: 4) {
            Text(parts.board.state.collector?.name ?? "")
                .font(.headline)
                .lineLimit(1)
                .accessibilityAddTraits(.isHeader)
                .frame(maxWidth: .infinity, alignment: .leading)
            if most > 0 {
                // For who cannot swipe, and to say that there are more.
                button("Earlier columns", "chevron.backward") { turn(first - 1) }.disabled(first == 0)
                button("More columns", "chevron.forward") { turn(first + 1) }.disabled(first == most)
            }
            button("Board settings", "gearshape") { look.showsBoardSettings = true }
                .popover(isPresented: $look.showsBoardSettings) {
                    BoardSettings(keepsScreenOn: parts.settings.board.keepsScreenOn) { isOn in
                        parts.changeBoard { $0.keepsScreenOn = isOn }
                    }
                }
            button("Browse", "sidebar.left") { parts.changeBoard { $0.isOn = false } }
                .accessibilityHint("Shows the list and the details side by side")
            button("Collectors", "desktopcomputer", action: actions.collectors)
        }
        .besideWindowControls()
        .padding(.leading, 16)
        .padding(.trailing, 8)
        .background(.bar)
        .overlay(alignment: .bottom) { Divider() }
        .accessibilityElement(children: .contain)
    }

    private func button(_ text: String, _ symbol: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol).font(.body.weight(.medium)).frame(minWidth: 44, minHeight: 44)
                .contentShape(.rect)
        }
        .accessibilityLabel(text)
    }
}

/// Leads from browse and from the phone's layout to the board.
struct ShowBoardButton: View {
    let parts: BoardParts

    var body: some View {
        Button("Show the board", systemImage: "rectangle.split.3x1") { parts.changeBoard { $0.isOn = true } }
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
    let content: ColumnContent
    let place: Int

    var body: some View {
        let _ = drawn("column \(place)")
        let state = parts.board.state
        VStack(spacing: 0) {
            ColumnHeader(parts: parts, content: content, place: place)
            // Without the search, whose field is not here: what it leaves out would be missed.
            PlaceList(state: state, view: view, parts: parts, selected: parts.desk.selected(in: state))
                .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .frame(maxWidth: .infinity)
        // From afar, an old copy has no colours.
        .grayscale(state.isOld ? 1 : 0)
        .environment(\.momentStep, Self.step)
        // VoiceOver reads one column after the other, not across them.
        .accessibilityElement(children: .contain)
    }

    /// Nil for Now.
    private var view: SavedView? {
        if case .view(let id) = content { parts.views.views[id] } else { nil }
    }
}

/// Says what the column shows, and chooses it.
private struct ColumnHeader: View {
    let parts: BoardParts
    let content: ColumnContent
    let place: Int

    var body: some View {
        let views = parts.views.views
        let choice = parts.settings.board
        let view: SavedView? = if case .view(let id) = content { views[id] } else { nil }
        let title = view?.shownName ?? Place.now.label
        Menu {
            Picker("This column shows", selection: shown) {
                Label(Place.now.label, systemImage: Place.now.symbol).tag(ColumnContent.now)
                ForEach(views.views) { Label($0.shownName, systemImage: $0.symbol).tag(ColumnContent.view($0.id)) }
            }
            .pickerStyle(.inline)
            if let view, let type = view.knownType {
                Button(type.formTitle, systemImage: ViewFormButton.symbol) { parts.viewDesk.openForm(view.id) }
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
                Image(systemName: view?.symbol ?? Place.now.symbol).foregroundStyle(.secondary)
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

    private var shown: Binding<ColumnContent> {
        Binding {
            content
        } set: { chosen in
            change { $0.show(chosen, at: place, of: parts.views.views) }
        }
    }

    private func change(_ how: (inout BoardChoice) -> Void) { withAnimation { parts.changeBoard(how) } }
}
