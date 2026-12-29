import Foundation
import Meaning
import Observation

/// Where one is on the board, and what one looks for there. The phone's layout, browse and the board all show
/// this one, so it stays when the device is turned or its window changes. Which session is open is in
/// `SessionDesk`.
@MainActor
@Observable
public final class BoardLook {
    /// The ID of the view that shows. Nil for the first one.
    public var view: String?
    /// As it is typed, for every view.
    public var search = ""
    public var isSearching = false
    /// The first column of the board that shows, where not all of them fit. It can be more than there are.
    public var column = 0
    /// Over the board or the list.
    public var showsScreenSettings = false
    /// Of each list, by its name, the ID of the row at its top. Nothing is drawn again for it.
    @ObservationIgnored public var tops: [String: String] = [:]
    /// Of each view of the counts, by its name, the group whose sessions show in place of the counts.
    public var openGroups: [String: OpenGroup] = [:]
    /// The troubles with the collector's tokens that I have read, by `ForgeTrouble.key`.
    public var dismissedTroubles: Set<String> = []
    /// How often it began anew, for the lists that show.
    public private(set) var resets = 0

    public init(view: String? = nil) { self.view = view }

    /// As at a start, where the last view shows again.
    public func reset() {
        search = ""
        isSearching = false
        column = 0
        tops = [:]
        openGroups = [:]
        resets += 1
    }

    /// The one of these that shows.
    public func shownView(of views: SavedViews) -> SavedView? { view.flatMap { views[$0] } ?? views.views.first }
}

/// A group of the counts that is open.
public struct OpenGroup: Hashable, Sendable {
    public var place: GroupPlace
    /// Stays when the last session has left the group.
    public var name: String
    /// With the whole name of a project, for VoiceOver.
    public var fullName: String

    public init(place: GroupPlace, name: String, fullName: String? = nil) {
        self.place = place
        self.name = name
        self.fullName = fullName ?? name
    }
}

/// Where one was when one left. The system may end the app soon after that, so it is in a file.
public struct LastLook: Hashable, Sendable {
    /// After this many seconds one has forgotten which session was open. The view stays.
    private static let aWhile = 600

    public var at: Instant
    public var view: String?
    public var session: SessionTarget?

    public init(at: Instant, view: String? = nil, session: SessionTarget? = nil) {
        self.at = at
        self.view = view
        self.session = session
    }

    public func isRecent(_ now: Instant) -> Bool { Self.isRecent(at, now: now) }

    public static func isRecent(_ at: Instant, now: Instant) -> Bool { (0...aWhile).contains(at.seconds(to: now)) }

    /// Nil when there is none that makes sense.
    public init?(file: URL) {
        guard case .text(let text) = StoredText(file), let json = jsonObject(of: text), let at = json.time("at")
        else { return nil }
        self.init(at: at)
        view = json.text("view").nonEmpty
        session = json.text("session").nonEmpty.map {
            SessionTarget($0, of: Fingerprint(text: json.text("collector")))
        }
    }

    /// On a full disk the app opens on the view before.
    public func write(to file: URL) {
        var json: JSONObject = ["at": .text(at.text)]
        json["view"] = view.map(JSON.text)
        json["session"] = session.map { .text($0.sessionId) }
        json["collector"] = session?.collector.map { .text($0.text) }
        try? writeWhole(file, json.jsonText)
    }
}

extension String {
    fileprivate var nonEmpty: String? { isEmpty ? nil : self }
}
