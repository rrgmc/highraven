import Board
import Meaning
import SwiftUI

/// The desktop's settings of the activity and of the notifications.
struct FeedForm: View {
    let state: BoardState
    @Binding var settings: FeedSettings
    var start = FormTab.filter(.state)

    var body: some View {
        FilterForm(state: state, filter: $settings.filter, ownTitle: "View", chosen: start) {
            Section {
                ForEach(FeedSettings.columnsOffered, id: \.self) { level in
                    Toggle("Show the \(level.title.lowercased())", isOn: isShown(level))
                }
            }
        } more: {
        }
    }

    private func isShown(_ level: GroupLevel) -> Binding<Bool> {
        Binding {
            settings.columns.contains(level)
        } set: {
            settings.setColumn(level, isShown: $0)
        }
    }
}
