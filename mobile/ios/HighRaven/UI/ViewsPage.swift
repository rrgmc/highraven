import Board
import Meaning
import SwiftUI

/// My view that shows.
struct ViewsPage: View {
    let shown: ShownView

    var body: some View {
        Group {
            if let type = shown.view.knownType {
                type.content(shown)
            } else {
                EmptyList(
                    title: "This view is of a kind that this version does not know. It is kept as it is."
                )
                .frame(maxHeight: .infinity, alignment: .top)
            }
        }
        .id(shown.view.id)
    }
}
