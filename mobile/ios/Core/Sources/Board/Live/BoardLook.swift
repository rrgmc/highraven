import Foundation
import Meaning
import Observation

/// The two places of the board.
public enum Place: String, CaseIterable, Sendable {
    /// What depends on me.
    case now
    /// My own views.
    case views
}

/// Where one is on the board, and what one looks for there. The phone's layout, browse and the board all show
/// this one, so it stays when the device is turned or its window changes. Which session is open is in
/// `SessionDesk`.
@MainActor
@Observable
public final class BoardLook {
    public var place: Place
    /// The ID of the view that shows. Nil for the first one.
    public var view: String?
    /// As it is typed, for both places.
    public var search = ""
    public var isSearching = false
    /// On Now.
    public var showsIdle = false
    /// The first column of the board that shows, where not all of them fit. It can be more than there are.
    public var column = 0
    /// Over the board.
    public var showsBoardSettings = false
    /// Of each list, by its name, the ID of the row at its top. Nothing is drawn again for it.
    @ObservationIgnored public var tops: [String: String] = [:]
    /// How often it began anew, for the lists that show.
    public private(set) var resets = 0

    public init(place: Place = .now, view: String? = nil) {
        self.place = place
        self.view = view
    }

    /// As at a start. The view stays chosen.
    public func reset() {
        place = .now
        search = ""
        isSearching = false
        showsIdle = false
        column = 0
        tops = [:]
        resets += 1
    }

    /// The one of these that shows.
    public func shownView(of views: SavedViews) -> SavedView? { view.flatMap { views[$0] } ?? views.views.first }
}

/// Where one was when one left. The system may end the app soon after that, so it is in a file.
public struct LastLook: Hashable, Sendable {
    /// After this many seconds one has forgotten where one was, and the app opens on Now.
    private static let aWhile = 600

    public var at: Instant
    public var place: Place
    public var view: String?
    public var session: SessionTarget?

    public init(at: Instant, place: Place, view: String? = nil, session: SessionTarget? = nil) {
        self.at = at
        self.place = place
        self.view = view
        self.session = session
    }

    public func isRecent(_ now: Instant) -> Bool { Self.isRecent(at, now: now) }

    public static func isRecent(_ at: Instant, now: Instant) -> Bool { (0...aWhile).contains(at.seconds(to: now)) }

    /// Nil when there is none that makes sense.
    public init?(file: URL) {
        guard case .text(let text) = StoredText(file), let json = jsonObject(of: text), let at = json.time("at"),
            let place = Place(rawValue: json.text("place"))
        else { return nil }
        self.init(at: at, place: place)
        view = json.text("view").nonEmpty
        session = json.text("session").nonEmpty.map {
            SessionTarget($0, of: Fingerprint(text: json.text("collector")))
        }
    }

    /// On a full disk the app opens on Now.
    public func write(to file: URL) {
        var json: JSONObject = ["at": .text(at.text), "place": .text(place.rawValue)]
        json["view"] = view.map(JSON.text)
        json["session"] = session.map { .text($0.sessionId) }
        json["collector"] = session?.collector.map { .text($0.text) }
        try? writeWhole(file, json.jsonText)
    }
}

extension String {
    fileprivate var nonEmpty: String? { isEmpty ? nil : self }
}
