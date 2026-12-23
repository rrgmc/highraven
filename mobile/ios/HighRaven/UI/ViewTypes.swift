import Board
import Meaning
import SwiftUI

/// The types of a view (docs/mobile.md, "Views"): each has its name, its settings, their form and what it
/// shows. To add one, add its case, and the compiler says what else it needs. From the second one on, the
/// page for a new view asks which.
///
/// The settings are those of the desktop's panel of this type. `ViewSettings` keeps what is not known in
/// them.
enum ViewType: String, CaseIterable, Identifiable {
    // As they are stored, also on the desktop, so they never change.
    case sessions

    var id: Self { self }

    /// Also the name of a new view.
    var label: String {
        switch self {
        case .sessions: "Sessions"
        }
    }

    /// One line, for the choice of a type.
    var about: String {
        switch self {
        case .sessions: "The sessions of every computer, in groups"
        }
    }

    var symbol: String {
        switch self {
        case .sessions: "list.bullet.rectangle"
        }
    }

    /// Of the button for the settings, and of their form.
    var formTitle: String {
        switch self {
        case .sessions: "Filter and groups"
        }
    }

    /// Those of a new view.
    var newSettings: JSONObject {
        switch self {
        case .sessions: SessionListSettings().json
        }
    }
}

/// A view on the screen, or its form.
@MainActor
struct ShownView {
    let state: BoardState
    let view: SavedView
    let parts: BoardParts
    /// As it is typed. Empty in the form.
    var search = SessionSearch()
    /// The ID of the session whose details are open beside it.
    var selected: String?

    /// Each change starts from what is stored by then, so that two quick taps both count.
    func settings<Settings: ViewSettings>(_: Settings.Type = Settings.self) -> Binding<Settings> {
        let (parts, view) = (parts, view)
        return Binding {
            Settings(json: (parts.views.views[view.id] ?? view).settings)
        } set: { settings in
            parts.viewDesk.change { $0[view.id]?.settings = settings.json }
        }
    }

    func openForm() { parts.viewDesk.openForm(view.id) }
}

extension ViewType {
    /// What the view shows. It is there only while it can be seen, so what it follows in a `task` ends with it.
    @MainActor @ViewBuilder
    func content(_ shown: ShownView) -> some View {
        switch self {
        case .sessions:
            let settings = shown.settings(SessionListSettings.self)
            SessionsView(
                state: shown.state, settings: SessionListSettings(json: shown.view.settings),
                name: "view:\(shown.view.id)", search: shown.search, look: shown.parts.look,
                selected: shown.selected, change: { $0(&settings.wrappedValue) }, edit: shown.openForm)
        }
    }

    /// Its settings. Each change counts at once.
    @MainActor @ViewBuilder
    func form(_ shown: ShownView) -> some View {
        switch self {
        case .sessions: SessionsForm(state: shown.state, settings: shown.settings())
        }
    }
}

extension SavedView {
    /// Nil for one that only a newer version knows.
    var knownType: ViewType? { ViewType(rawValue: type) }

    /// One without a name, which only another version can have written, goes by its type.
    var shownName: String {
        let isNamed = !name.allSatisfy(\.isWhitespace)
        return isNamed ? name : knownType?.label ?? (type.isEmpty ? "No name" : type)
    }

    var symbol: String { knownType?.symbol ?? "questionmark.square.dashed" }
}
