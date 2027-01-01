import Board
import Foundation
import Meaning

// What the menu of a session says, and how a change of it ended. The texts are those of the Android app.

extension MenuOffer {
    /// Why nothing can be changed now. Nil when it can.
    func whyNot(underWay: SessionChange?) -> String? {
        if !isLive { return "Nothing can be changed while \(collector?.name ?? "the collector") is not connected." }
        return underWay?.underWayText
    }
}

extension SessionChange {
    var underWayText: String {
        switch self {
        case .archive(true): "Hiding…"
        case .archive(false): "Unhiding…"
        case .setCategory: "Setting the category…"
        case .setAside(.some): "Setting aside…"
        case .setAside(nil): "Taking back…"
        case .setLevel(_, nil): "Setting the level…"
        case .setLevel(_, .some): "Changing the note…"
        case .setSwitch(_, true): "Marking the session…"
        case .setSwitch(_, false): "Removing the mark…"
        case .setTitle(.some): "Renaming…"
        case .setTitle(nil): "Restoring the title…"
        }
    }
}

extension ChangeResult {
    /// With the categories, the levels and the switches of the board that shows.
    func text(_ data: BoardData) -> String {
        let title = shortened(asked.title).nonEmpty ?? "(no title)"
        switch (answer, asked.change) {
        case (.noAnswer, _): return "\(asked.collectorName) did not answer, so the change may not have been made."
        case (.outdated, _): return "It waits for something else by now: \(title)"
        case (.refused, _): return "\(asked.collectorName) did not take the change."
        case (.unknown, .setCategory):
            return "\(asked.collectorName) does not know this session or this category any more."
        case (.unknown, _): return "\(asked.collectorName) does not know this session any more."
        case (.done, .archive(let isArchived)): return "\(isArchived ? "Hidden" : "No longer hidden"): \(title)"
        case (.done, .setAside(let wait)): return "\(wait == nil ? "Taken back" : "Set aside"): \(title)"
        case (.done, .setCategory(nil)): return "The project’s category: \(title)"
        case (.done, .setCategory(0)): return "No category: \(title)"
        case (.done, .setCategory(let id?)): return "Category \(data.categories.name(of: id)): \(title)"
        case (.done, .setLevel(let level, nil)): return "\(Texts.level(data.attention, level)): \(title)"
        case (.done, .setLevel(_, "")): return "Note removed: \(title)"
        case (.done, .setLevel): return "Note saved: \(title)"
        case (.done, .setSwitch(let id, let isOn)):
            return "\(isOn ? "Marked" : "No longer marked") as \(Texts.switchName(data.attention, id)): \(title)"
        case (.done, .setTitle(let new)): return "\(new == nil ? "Original title restored" : "Renamed"): \(title)"
        }
    }

    /// Enough to know which one it is, as a message has to leave room for its button.
    private func shortened(_ title: String) -> String {
        title.count <= 60 ? title : title.prefix(60).trimmingCharacters(in: .whitespaces) + "…"
    }
}

extension LookAnswer {
    /// Nil when it is made.
    func trouble(_ collector: String) -> String? {
        switch self {
        case .done: nil
        case .readOnly: "\(collector) copies the pills from its primary. Change them there."
        case .refused: "\(collector) did not take the change."
        case .noAnswer: "\(collector) did not answer, so the change may not have been made."
        }
    }
}

extension PillOwner {
    /// "Machine: laptop", or "Project: shop"
    var text: String { field.spoken(shortName) }

    /// "Project: example/shop"
    var spoken: String { field.spoken(name) }

    var shortName: String { field.shortName(of: name) }
}

extension PillLook.Shows {
    var label: String {
        switch self {
        case .name: "Name"
        case .text: "Short text"
        case .icon: "Icon only"
        }
    }
}
