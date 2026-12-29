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

    /// Once, before anything shows.
    public func load() {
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
        var settings = SessionListSettings()
        settings.filter.status.exclude = [StatusKind.ended.rawValue]
        settings.group = [.status]
        for kind in [StatusKind.finished, .idle] {
            settings.setCollapsed("\(GroupLevel.status.rawValue)=\(kind.rawValue)", true)
        }
        return SavedView(id: "now", name: name, type: SavedView.sessions, settings: settings.json)
    }

    public nonisolated static func byProjectView(_ name: String) -> SavedView {
        var settings = SessionListSettings()
        settings.filter.state.exclude = [SessionState.ended.rawValue]
        settings.group = [.project]
        return SavedView(id: "by-project", name: name, type: SavedView.sessions, settings: settings.json)
    }

    public nonisolated static func activityView(_ name: String) -> SavedView {
        SavedView(id: "activity", name: name, type: SavedView.activity, settings: FeedSettings().json)
    }
}
