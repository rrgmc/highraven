import Board
import Meaning
import SwiftUI

/// My view that shows. The tabs of several and the form of one belong here.
struct ViewsPage: View {
    let state: BoardState
    let view: SavedView
    let search: SessionSearch
    let parts: BoardParts
    /// The ID of the session whose details are open beside it.
    var selected: String?

    var body: some View {
        // Each type of a view has its line here.
        switch view.type {
        case SavedView.sessions:
            SessionsView(
                state: state, settings: SessionListSettings(json: view.settings), name: "view:\(view.id)",
                search: search, look: parts.look, selected: selected
            ) { how in
                parts.changeViews { views in
                    // From what is stored by then.
                    var settings = SessionListSettings(json: views[view.id]?.settings ?? [:])
                    how(&settings)
                    views[view.id]?.settings = settings.json
                }
            }
            .id(view.id)
        default:
            EmptyList(
                title: "This view is of a kind that this version does not know. It is kept as it is."
            )
            .frame(maxHeight: .infinity, alignment: .top)
        }
    }
}
