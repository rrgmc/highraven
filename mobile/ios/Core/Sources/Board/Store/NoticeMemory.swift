import Foundation
import Meaning

/// What this device must not forget about its notices, in one file: which waits it has shown, and whether it
/// asked about the permission. Without the file, or with a damaged one, it starts afresh.
@MainActor
public final class NoticeMemory {
    /// The collector tells again of the last hour at most, and another one of the same waits.
    private static let mostShown = 300

    private let file: URL
    /// The oldest first.
    private var shown: [String] = []
    /// Whether the user was led to the permission once. It is not offered again.
    public private(set) var wasOffered = false

    public init(file: URL) {
        self.file = file
    }

    /// Once, before anything else.
    public func load() {
        guard case .text(let text) = StoredText(file), let json = jsonObject(of: text) else { return }
        shown = json.texts("shown").suffix(Self.mostShown)
        wasOffered = json.flag("offered")
    }

    public func setOffered() {
        wasOffered = true
        write()
    }

    func wasShown(_ wait: String) -> Bool { shown.contains(wait) }

    func setShown(_ waits: [String]) {
        shown = (shown + waits).suffix(Self.mostShown)
        write()
    }

    /// On a full disk it is remembered until the app ends.
    private func write() {
        let json: JSONObject = [
            "version": .integer(1), "offered": .bool(wasOffered), "shown": .list(shown.map(JSON.text)),
        ]
        try? writeWhole(file, json.jsonText)
    }
}
