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
        case .archive(true): "Archiving…"
        case .archive(false): "Unarchiving…"
        case .setCategory: "Setting the category…"
        case .setAside(.some): "Setting aside…"
        case .setAside(nil): "Taking back…"
        }
    }
}

extension ChangeResult {
    func text(_ categories: Categories) -> String {
        let title = shortened(asked.title).nonEmpty ?? "(no title)"
        switch (answer, asked.change) {
        case (.noAnswer, _): return "\(asked.collectorName) did not answer, so the change may not have been made."
        case (.outdated, _): return "It waits for something else by now: \(title)"
        case (.refused, _): return "\(asked.collectorName) did not take the change."
        case (.unknown, .setCategory):
            return "\(asked.collectorName) does not know this session or this category any more."
        case (.unknown, _): return "\(asked.collectorName) does not know this session any more."
        case (.done, .archive(let isArchived)): return "\(isArchived ? "Archived" : "Unarchived"): \(title)"
        case (.done, .setAside(let wait)): return "\(wait == nil ? "Taken back" : "Set aside"): \(title)"
        case (.done, .setCategory(nil)): return "The project’s category: \(title)"
        case (.done, .setCategory(0)): return "No category: \(title)"
        case (.done, .setCategory(let id?)): return "Category \(categories.name(of: id)): \(title)"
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
        case .tooOld: "\(collector) takes no pills from a phone yet. Update High Raven on that computer."
        case .refused: "\(collector) did not take the change."
        case .noAnswer: "\(collector) did not answer, so the change may not have been made."
        }
    }
}

extension PillOwner {
    /// "Machine: laptop"
    var text: String { "\(field.spoken): \(name)" }
}

extension PillLook.Shows {
    var label: String {
        switch self {
        case .name: "Full name"
        case .text: "Short text"
        case .icon: "Icon only"
        }
    }
}
