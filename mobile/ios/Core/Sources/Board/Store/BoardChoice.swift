import Foundation
import Meaning

/// The board as it was chosen on this device (docs/mobile.md, "Tablet: board").
public struct BoardChoice: Hashable, Sendable {
    public static let mostColumns = 3

    /// A wide window has the board, not browse.
    public var isOn = false
    /// While a wide window shows, with the board or browse.
    public var keepsScreenOn = false
    /// The IDs of the views. Nil until one is chosen. It can name views that are gone.
    private var chosen: [String]?

    /// Before each stored ID, from when a column could show something that was no view.
    private static let start = "view:"
    /// That one is a view now, with this ID.
    private static let oldNow = "now"

    public init() {}

    init(json: JSONObject) {
        isOn = json.flag("on")
        keepsScreenOn = json.flag("keep_screen_on")
        if case .list = json["columns"] { chosen = json.texts("columns").compactMap(Self.view(of:)) }
    }

    private static func view(of column: String) -> String? {
        if column == oldNow { return column }
        return column.hasPrefix(start) ? String(column.dropFirst(start.count)) : nil
    }

    /// What only a newer version knows of it stays.
    func write(to json: inout JSONObject) {
        json["on"] = .bool(isOn)
        json["keep_screen_on"] = .bool(keepsScreenOn)
        if let chosen { json["columns"] = .list(chosen.map { .text(Self.start + $0) }) }
    }

    /// The IDs of their views, from the left. There is always one, and no two show the same: a list keeps its
    /// place by its name. At first they are the first views. A column goes with its view.
    public func columns(of views: SavedViews) -> [String] {
        let all = views.views.map(\.id)
        var columns: [String] = []
        for one in chosen ?? all where all.contains(one) && !columns.contains(one) { columns.append(one) }
        return Array((columns.isEmpty ? Array(all.prefix(1)) : columns).prefix(Self.mostColumns))
    }

    /// The column that showed it gets what this one had.
    public mutating func show(_ view: String, at place: Int, of views: SavedViews) {
        var columns = columns(of: views)
        guard columns.indices.contains(place) else { return }
        if let other = columns.firstIndex(of: view) { columns[other] = columns[place] }
        columns[place] = view
        chosen = columns
    }

    /// What one more column would show. Nil when there is no room or nothing left for it.
    public func next(of views: SavedViews) -> String? {
        let columns = columns(of: views)
        return columns.count < Self.mostColumns ? views.views.map(\.id).first { !columns.contains($0) } : nil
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
}
