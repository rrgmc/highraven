import Board
import Meaning
import SwiftUI

/// The layout of a wide window: the views, the list and the details of the selected session beside each other.
struct Browse: View {
    /// From this width on there is room for all three beside each other. Below it the first one folds away.
    nonisolated static let widthForAll = 980.0
    /// From this width on there is room for the list beside the details, or beside the views. In a narrower
    /// window the system would lay the one over the other, so that one has the phone's layout.
    nonisolated static let widthForTwo = 735.0

    let parts: BoardParts
    let actions: ShellActions
    @State private var columns = NavigationSplitViewVisibility.automatic

    var body: some View {
        let state = parts.board.state
        return NavigationSplitView(columnVisibility: $columns) {
            sidebar(state).navigationSplitViewColumnWidth(min: 180, ideal: 210, max: 280)
        } content: {
            BoardPage(parts: parts, actions: actions, selected: parts.desk.selected(in: state))
                .navigationSplitViewColumnWidth(min: 280, ideal: 350, max: 440)
        } detail: {
            NavigationStack {
                Group {
                    if parts.desk.open == nil {
                        ContentUnavailableView(
                            "No session is selected", systemImage: "sidebar.squares.leading",
                            description: Text("Choose one in the list to see its details here."))
                    } else {
                        SessionPage(parts: parts, actions: actions, hasBanner: false, hasMenu: false)
                            .navigationTitle("Session")
                            .navigationBarTitleDisplayMode(.inline)
                    }
                }
                .toolbar {
                    if let open = parts.desk.open { SessionMenuItem(open: open, parts: parts) }
                    // At the end of the window, where the board has the same two.
                    WindowButtons(parts: parts, actions: actions)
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

    private func sidebar(_ state: BoardState) -> some View {
        List(selection: choice) {
            Section("Views") {
                ForEach(parts.views.views.views) { view in
                    Label(view.shownName, systemImage: view.symbol)
                        .modifier(WithViewMenu(view: view, parts: parts, isColumn: true))
                        .tag(view.id)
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

    private var choice: Binding<String?> {
        Binding {
            parts.look.shownView(of: parts.views.views)?.id
        } set: { chosen in
            if let chosen { parts.viewDesk.show(chosen) }
        }
    }
}
