import Board
import Meaning
import SwiftUI

/// The layout of a wide window: the views and the list, with the details of the selected session over them.
struct Browse: View {
    /// From this width on there is room for the list beside the views. In a narrower window the system would lay
    /// the one over the other, so that one has the phone's layout.
    nonisolated static let widthForTwo = 735.0

    let parts: BoardParts
    let actions: ShellActions
    /// Of the window.
    let width: Double
    /// There is always room for both.
    @State private var columns = NavigationSplitViewVisibility.all

    var body: some View {
        let state = parts.board.state
        return DetailsDrawer(parts: parts, actions: actions, width: width) {
            NavigationSplitView(columnVisibility: $columns) {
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
