import Board
import Meaning
import SwiftUI

/// The desktop's settings of the session counts.
struct CountsForm: View {
    let state: BoardState
    @Binding var settings: SessionCountsSettings
    var start = FormTab.filter(.status)
    @Environment(\.parts) private var parts

    var body: some View {
        FilterForm(
            state: state, filter: $settings.filter, archived: $settings.archivedChoice, ownTitle: "View", chosen: start
        ) {
            GroupLevels(
                group: $settings.group, hasIcons: $settings.groupIcons,
                about: "The icons that you chose for the pills, and the logos of the agents.")
            Section {
                Picker("Show as", selection: $settings.look) {
                    ForEach(CountsLook.allCases, id: \.self) { Text($0.title) }
                }
                Toggle("Center the text in the boxes", isOn: $settings.centered)
            }
        }
        .safeAreaInset(edge: .bottom, spacing: 0) { WhatShows(state: state, settings: settings.asList) }
        .task(id: settings.archived) {
            if settings.archived { await parts?.board.keepArchived() }
        }
    }
}

extension CountsLook {
    var title: String {
        switch self {
        case .boxes: "Large boxes"
        case .lines: "Compact lines"
        case .cards: "Cards"
        case .table: "Table"
        }
    }
}
