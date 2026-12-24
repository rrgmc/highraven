import Foundation

extension SessionLook {
    /// The look that a view had before there were layouts: that of its switches, and with the symbols of all
    /// views where it did not choose its own.
    public init(switches settings: SessionListSettings, inAll: SymbolLook) {
        self.init()
        let symbols = settings.symbols.over(inAll)
        if symbols.state { state = .symbol }
        if symbols.status { status = .symbol }
        if !settings.tasks { progress = .hidden }
        summary = settings.summaries
        if !settings.repositories { repositories = .hidden }
        if !settings.pulls { pulls = .hidden }
        if !settings.context { context = .hidden }
        lastActivity = settings.times
    }
}

/// Gives each view of the sessions a layout that looks as it did before there were any: Full, or one named
/// after the first view that has it. The look of the whole app, `inAll`, becomes the default. The old switches
/// stay in the views. A view that names a layout is left alone, and so is everything once
/// `SessionLayouts.isConverted` says that it was done.
///
/// It does not say so itself. Write the layouts first, so that no view names one that is not there, then the
/// views, and then `isConverted`. An app that ends in between begins again, and finds the layouts that it has
/// made.
public func convertLooks(
    _ views: inout SavedViews, _ layouts: inout SessionLayouts, inAll: SymbolLook,
    newId: () -> String = { UUID().uuidString.lowercased() }
) {
    if layouts.isConverted { return }
    func id(of look: SessionLook, name: String) -> String {
        if let known = layouts.first(with: look) { return known.id }
        let id = newId()
        layouts.add(id, name: name, look: look)
        return id
    }
    for view in views.views where view.type == SavedView.sessions {
        let settings = SessionListSettings(json: view.settings)
        guard settings.layout.isEmpty else { continue }
        // Only this key: the switches stay as they were written.
        let id = id(of: SessionLook(switches: settings, inAll: inAll), name: view.name)
        views[view.id]?.settings[SessionListSettings.layoutKey] = .text(id)
    }
    layouts.setDefault(id(of: SessionLook(switches: SessionListSettings(), inAll: inAll), name: "From Settings"))
}
