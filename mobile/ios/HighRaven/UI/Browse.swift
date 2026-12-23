import Board
import Meaning
import SwiftUI

/// The layout of a wide window: Now and the views, the list, and the details of the selected session.
struct Browse: View {
    /// From this width on there is room for all three. Below it the first one folds away.
    nonisolated static let widthForAll = 980.0
    /// From this width on there is room for the list beside the details. In a narrower window the system would
    /// lay the list over them, so that one has the phone's layout.
    nonisolated static let widthForTwo = 735.0

    let parts: BoardParts
    let actions: ShellActions
    @State private var columns = NavigationSplitViewVisibility.automatic

    private enum Choice: Hashable {
        case now
        case view(String)
    }

    var body: some View {
        let state = parts.board.state
        NavigationSplitView(columnVisibility: $columns) {
            sidebar(state).navigationSplitViewColumnWidth(min: 180, ideal: 210, max: 280)
        } content: {
            BoardPage(parts: parts, actions: actions, place: parts.look.place, selected: selected(state))
                .navigationSplitViewColumnWidth(min: 280, ideal: 350, max: 440)
        } detail: {
            NavigationStack {
                if parts.desk.open == nil {
                    ContentUnavailableView(
                        "No session is selected", systemImage: "sidebar.squares.leading",
                        description: Text("Choose one in the list to see its details here."))
                } else {
                    SessionPage(parts: parts, actions: actions, hasBanner: false)
                        .navigationTitle("Session")
                        .navigationBarTitleDisplayMode(.inline)
                }
            }
        }
        .navigationSplitViewStyle(.balanced)
        .saysChanges(parts)
        // Only when it gets another width: what is folded by hand stays so.
        .onGeometryChange(for: Bool.self) {
            $0.size.width >= Self.widthForAll
        } action: { hasRoom in
            columns = hasRoom ? .all : .doubleColumn
        }
    }

    /// The one in the list whose details show.
    private func selected(_ state: BoardState) -> String? {
        guard let target = parts.desk.open?.target,
            target.collector == nil || target.collector == state.collector?.fingerprint
        else { return nil }
        return target.sessionId
    }

    private func sidebar(_ state: BoardState) -> some View {
        List(selection: choice) {
            Label(Place.now.label, systemImage: Place.now.symbol).tag(Choice.now)
            Section(Place.views.label) {
                ForEach(parts.views.views.views) { view in
                    Label(view.shownName, systemImage: view.symbol)
                        .modifier(WithViewMenu(view: view, parts: parts, isColumn: true))
                        .tag(Choice.view(view.id))
                }
                .onMove(perform: move)
                Button("Add a view…", systemImage: "plus", action: parts.viewDesk.openAdd)
            }
        }
        .navigationTitle(state.collector?.name ?? "")
        .navigationBarTitleDisplayMode(.inline)
    }

    /// Dragged to before the one at `to`.
    private func move(from: IndexSet, to: Int) {
        guard let at = from.first else { return }
        parts.viewDesk.move(parts.views.views.views[at].id, by: to > at ? to - at - 1 : to - at)
    }

    private var choice: Binding<Choice?> {
        let look = parts.look
        return Binding {
            look.place == .now ? .now : look.shownView(of: parts.views.views).map { .view($0.id) }
        } set: { chosen in
            switch chosen {
            case .now: look.place = .now
            case .view(let id):
                parts.viewDesk.show(id)
            case nil: break
            }
        }
    }
}
