import Foundation
import Meaning

/// What one column of the board shows.
public enum ColumnContent: Hashable, Sendable {
    case now
    /// The ID of the view.
    case view(String)

    private static let nowName = "now"
    private static let viewStart = "view:"

    init?(name: String) {
        if name == Self.nowName {
            self = .now
        } else if name.hasPrefix(Self.viewStart) {
            self = .view(String(name.dropFirst(Self.viewStart.count)))
        } else {
            return nil
        }
    }

    var name: String {
        switch self {
        case .now: Self.nowName
        case .view(let id): Self.viewStart + id
        }
    }
}

/// The board as it was chosen on this device (docs/mobile.md, "Tablet: board").
public struct BoardChoice: Hashable, Sendable {
    public static let mostColumns = 3

    /// A wide window has the board, not browse.
    public var isOn = false
    /// While the board shows.
    public var keepsScreenOn = false
    /// Nil until one is chosen. It can name views that are gone.
    private var chosen: [ColumnContent]?

    public init() {}

    init(json: JSONObject) {
        isOn = json.flag("on")
        keepsScreenOn = json.flag("keep_screen_on")
        if case .list = json["columns"] { chosen = json.texts("columns").compactMap(ColumnContent.init(name:)) }
    }

    /// What only a newer version knows of it stays.
    func write(to json: inout JSONObject) {
        json["on"] = .bool(isOn)
        json["keep_screen_on"] = .bool(keepsScreenOn)
        if let chosen { json["columns"] = .list(chosen.map { .text($0.name) }) }
    }

    /// From the left. There is always one, and no two show the same: a list keeps its place by its name. At
    /// first they are Now and the first views. A column goes with its view.
    public func columns(of views: SavedViews) -> [ColumnContent] {
        let all = Self.all(views)
        var columns: [ColumnContent] = []
        for one in chosen ?? all where all.contains(one) && !columns.contains(one) { columns.append(one) }
        return columns.isEmpty ? [.now] : Array(columns.prefix(Self.mostColumns))
    }

    /// The column that showed it gets what this one had.
    public mutating func show(_ content: ColumnContent, at place: Int, of views: SavedViews) {
        var columns = columns(of: views)
        guard columns.indices.contains(place) else { return }
        if let other = columns.firstIndex(of: content) { columns[other] = columns[place] }
        columns[place] = content
        chosen = columns
    }

    /// What one more column would show. Nil when there is no room or nothing left for it.
    public func next(of views: SavedViews) -> ColumnContent? {
        let columns = columns(of: views)
        return columns.count < Self.mostColumns ? Self.all(views).first { !columns.contains($0) } : nil
    }

    /// At the end.
    public mutating func addColumn(of views: SavedViews) {
        if let next = next(of: views) { chosen = columns(of: views) + [next] }
    }

    /// The last one stays.
    public mutating func removeColumn(at place: Int, of views: SavedViews) {
        var columns = columns(of: views)
        guard columns.count > 1, columns.indices.contains(place) else { return }
        columns.remove(at: place)
        chosen = columns
    }

    private static func all(_ views: SavedViews) -> [ColumnContent] { [.now] + views.views.map { .view($0.id) } }
}
