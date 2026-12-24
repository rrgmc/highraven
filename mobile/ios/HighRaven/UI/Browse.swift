import Board
import Meaning
import SwiftUI

/// The layout of a wide window: the views and the list, with the details of the selected session over them or
/// beside them, as it was chosen.
struct Browse: View {
    /// From this width on there is room for all three beside each other. Below it the first one folds away.
    nonisolated static let widthForAll = 980.0
    /// From this width on there is room for the list beside the details, or beside the views. In a narrower
    /// window the system would lay the one over the other, so that one has the phone's layout.
    nonisolated static let widthForTwo = 735.0

    let parts: BoardParts
    let actions: ShellActions
    /// Of the window.
    let width: Double
    @State private var columns = NavigationSplitViewVisibility.automatic
    /// The same without the details beside the list, where there is always room for both.
    @State private var twoColumns = NavigationSplitViewVisibility.all

    var body: some View {
        if parts.settings.hasDetailsBeside { beside } else { over }
    }

    private var over: some View {
        let state = parts.board.state
        return DetailsDrawer(parts: parts, actions: actions, width: width) {
            NavigationSplitView(columnVisibility: $twoColumns) {
                sidebar(state).navigationSplitViewColumnWidth(min: 180, ideal: 210, max: 280)
            } detail: {
                NavigationStack {
                    BoardPage(
                        parts: parts, actions: actions, hasBoard: true, selected: parts.desk.selected(in: state))
                }
            }
            .navigationSplitViewStyle(.balanced)
        }
    }

    private var beside: some View {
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
                        SessionPage(parts: parts, actions: actions, hasBanner: false)
                            .navigationTitle("Session")
                            .navigationBarTitleDisplayMode(.inline)
                    }
                }
                // Here, as the bar of the list is full.
                .toolbar { ToolbarItem(placement: .primaryAction) { ShowBoardButton(parts: parts) } }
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
