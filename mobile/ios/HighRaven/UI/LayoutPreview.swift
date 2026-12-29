import Board
import Meaning
import SwiftUI

/// How a list looks with a session layout: rows of the real list, with the app's own invented sessions. Nothing
/// in it can be tapped, and its times stand still.
struct LayoutPreview: View {
    let look: SessionLook
    let rows: RowsLook
    @Environment(\.dynamicTypeSize) private var size

    var body: some View {
        let list = PreviewSessions.list
        let grounds = list.rows.grounds(rows, order: PreviewSessions.settings.order)
        // As with several accounts, or the choice for the account would change nothing here.
        let plain = ListLook(look, rows: rows, group: PreviewSessions.settings.group, hasSeveralAccounts: true)
        let moment = Moment(now: PreviewSessions.now, zone: .gmt)
        let rowLook = WidestNumbers().measured(plain, for: list.rows, moment: moment, size: size)
        VStack(spacing: 0) {
            ForEach(list.rows, id: \.id) { row in
                if case .session(let session, _) = row {
                    SessionRow(session: session, list: rowLook, moment: moment)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background { grounds[session.id]?.fill() }
                        // As one, like the button that it is in a list.
                        .accessibilityElement(children: .combine)
                    Divider()
                }
            }
        }
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Preview, with invented sessions")
    }
}

/// Chooses a layout, or to follow the default one, which it names.
struct LayoutPicker: View {
    let layouts: SessionLayouts
    @Binding var chosen: String
    /// As every line of a menu has.
    var hasPicture = false

    var body: some View {
        Picker(selection: known) {
            Text("Default (\(layouts.standard.name))").tag("")
            ForEach(layouts.all) { Text($0.name).tag($0.id) }
        } label: {
            if hasPicture { Label("Layout", systemImage: "list.dash") } else { Text("Layout") }
        }
    }

    private var known: Binding<String> { Binding(get: { layouts.chosen(chosen) }, set: { chosen = $0 }) }
}

/// The same in the menu of a view. Nothing for a view without sessions.
struct ViewLayoutPicker: View {
    let view: SavedView
    let parts: BoardParts

    var body: some View {
        if view.knownType == .sessions {
            LayoutPicker(
                layouts: parts.layouts.layouts,
                chosen: Binding {
                    SessionListSettings(json: view.settings).layout
                } set: {
                    parts.viewDesk.choose(layout: $0, for: view.id)
                }, hasPicture: true
            )
            .pickerStyle(.menu)
        }
    }
}
