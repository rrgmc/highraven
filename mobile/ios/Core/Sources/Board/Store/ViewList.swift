import Foundation
import Meaning
import Observation

/// This device's views, in one file, for whichever collector shows. A change counts at once. What a newer
/// version wrote is never written over when it is not understood, and a file that is no JSON at all is set
/// aside.
@MainActor
@Observable
public final class ViewList {
    private enum Stored {
        case good
        case broken
        case notForUs
    }

    private static let version = 1

    /// Never without a view, and each has an ID of its own.
    public private(set) var views: SavedViews

    @ObservationIgnored private let file: URL
    @ObservationIgnored private let now: SavedView
    @ObservationIgnored private var stored = Stored.good

    /// With the two that the first start makes, called so, until `load` finds others.
    public init(file: URL, nowName: String, byProjectName: String) {
        self.file = file
        now = Self.nowView(nowName)
        views = SavedViews([now, Self.byProjectView(byProjectName)])
        views.hadNow = true
    }

    /// Once, before anything shows. `also` is a third view, for a new installation: one that already had an
    /// earlier version has no file either until a view was changed, so the caller has to know.
    public func load(also: SavedView? = nil) {
        let text = StoredText(file)
        guard case .text(let data) = text else {
            if case .unreadable = text {
                stored = .notForUs
            } else if let also {
                views.add(also)
                // The next start is no first one, and would not make it again.
                _ = write()
            }
            return
        }
        let json = jsonObject(of: data)
        if let json, Self.isWhole(json) {
            var found = SavedViews(json: json)
            // One that had views before gets Now too, once: later it is a view as any other.
            let getsNow = !found.hadNow
            if getsNow {
                found.add(now)
                found.move(now.id, by: -found.views.count)
                found.hadNow = true
            }
            views = found.withOwnIds
            if getsNow { _ = write() }
        } else {
            stored = (json?.integer("version") ?? 0) > Self.version ? .notForUs : .broken
        }
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(_ how: (inout SavedViews) -> Void) -> Bool {
        var changed = views
        how(&changed)
        if !changed.views.isEmpty { views = changed }
        return write()
    }

    private func write() -> Bool {
        if stored == .notForUs { return false }
        do {
            if stored == .broken {
                let aside = file.appendingPathExtension("broken")
                try? FileManager.default.removeItem(at: aside)
                try FileManager.default.moveItem(at: file, to: aside)
                stored = .good
            }
            try writeWhole(file, views.json.jsonText)
            return true
        } catch {
            return false
        }
    }

    /// One view that is no object would be lost when the file is written again.
    private static func isWhole(_ json: JSONObject) -> Bool {
        guard case .list(let views) = json["views"], !views.isEmpty else { return false }
        return views.allSatisfy { if case .object = $0 { true } else { false } }
    }

    /// What needs me first, by status, without what is over (docs/mobile.md, "Views").
    public nonisolated static func nowView(_ name: String) -> SavedView {
        var settings = SessionListSettings()
        settings.filter.status.exclude = [StatusKind.merged.rawValue, StatusKind.ended.rawValue]
        settings.group = [.status]
        settings.setCollapsed("\(GroupLevel.status.rawValue)=\(StatusKind.idle.rawValue)", true)
        return SavedView(id: "now", name: name, type: SavedView.sessions, settings: settings.json)
    }

    public nonisolated static func byProjectView(_ name: String) -> SavedView {
        var settings = SessionListSettings()
        settings.filter.state.exclude = [SessionState.ended.rawValue]
        settings.group = [.project]
        return SavedView(id: "by-project", name: name, type: SavedView.sessions, settings: settings.json)
    }

    /// The one that a new installation has beside it.
    public nonisolated static func activityView(_ name: String) -> SavedView {
        SavedView(id: "activity", name: name, type: SavedView.activity, settings: FeedSettings().json)
    }
}
