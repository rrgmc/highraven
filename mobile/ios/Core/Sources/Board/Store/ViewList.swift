import Foundation
import Meaning
import Observation

/// This device's views, in one file, for whichever collector shows. A change counts at once. What a newer
/// version wrote is never written over when it is not understood, and a file that is no JSON at all is set
/// aside.
@MainActor
@Observable
public final class ViewList {
    private static let version = 1

    /// Never without a view, and each has an ID of its own.
    public private(set) var views: SavedViews

    @ObservationIgnored private var file: KeptFile

    /// With the views of a first start, at least one, until `load` finds others.
    public init(file: URL, first: [SavedView]) {
        self.file = KeptFile(file)
        views = SavedViews(first)
    }

    /// Once, before anything shows. `wasUsed` is whether the app was used here before. Until 1.15 the views of the
    /// first start were written only once one was changed, and those without a file go on as they were.
    public func load(wasUsed: Bool = false) {
        if !file.exists {
            if wasUsed { views = views.asBefore }
            _ = file.write(views.json)
            return
        }
        let found = file.read(version: Self.version) { $0.hasObjects("views") && !$0.objects("views").isEmpty }
        if let found { views = SavedViews(json: found).withOwnIds }
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(_ how: (inout SavedViews) -> Void) -> Bool {
        var changed = views
        how(&changed)
        if !changed.views.isEmpty { views = changed }
        return file.write(views.json)
    }

    /// What needs me first, by status, without what is over (docs/mobile.md, "Views").
    public nonisolated static func nowView(_ name: String) -> SavedView {
        var settings = SessionListSettings.ofNewList
        settings.group = [.status]
        for kind in [StatusKind.finished, .idle] {
            settings.setCollapsed("\(GroupLevel.status.rawValue)=\(kind.rawValue)", true)
        }
        return SavedView(id: "now", name: name, type: SavedView.sessions, settings: settings.json)
    }

    public nonisolated static func byProjectView(_ name: String) -> SavedView {
        var settings = SessionListSettings.ofNewList
        settings.group = [.project]
        return SavedView(id: "by-project", name: name, type: SavedView.sessions, settings: settings.json)
    }

    public nonisolated static func activityView(_ name: String) -> SavedView {
        SavedView(id: "activity", name: name, type: SavedView.activity, settings: FeedSettings().json)
    }
}

extension SavedViews {
    /// The views of a first start as they were until 1.15: without the favorites first, and what is on hold last.
    fileprivate var asBefore: SavedViews {
        SavedViews(
            views.map { view in
                var view = view
                view.settings["favorites_first"] = nil
                view.settings["held_last"] = nil
                return view
            })
    }
}
