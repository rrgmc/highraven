import Foundation
import Meaning
import Observation

/// What was chosen for the whole app on this device, in one file. Without the file, or with a damaged one,
/// the defaults.
@MainActor
@Observable
public final class AppSettings {
    public private(set) var board = BoardChoice()

    /// Since when the user has paused the app, on disk as the system ends the app when it likes. Only the
    /// user ends a pause.
    public private(set) var pausedSince: Instant?

    /// Nil follows the system.
    public private(set) var textSize: TextSize?

    @ObservationIgnored private let file: URL
    /// As it was read. What only a newer version knows of it is written back.
    @ObservationIgnored private var stored: JSONObject = [:]

    public init(file: URL) {
        self.file = file
    }

    /// Once, before anything shows.
    public func load() {
        if case .text(let text) = StoredText(file) { stored = jsonObject(of: text) ?? [:] }
        board = BoardChoice(json: stored.object("board"))
        pausedSince = stored.time("paused_since")
        textSize = TextSize(rawValue: stored.integer("text_percent"))
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(board choice: BoardChoice) -> Bool {
        board = choice
        var json = stored.object("board")
        choice.write(to: &json)
        stored["board"] = .object(json)
        return write()
    }

    /// The same.
    @discardableResult
    public func change(pausedSince since: Instant?) -> Bool {
        pausedSince = since
        stored["paused_since"] = since.map { .text($0.text) }
        return write()
    }

    /// The same.
    @discardableResult
    public func change(textSize size: TextSize?) -> Bool {
        textSize = size
        stored["text_percent"] = size.map { .integer($0.rawValue) }
        return write()
    }

    private func write() -> Bool {
        if stored["version"] == nil { stored["version"] = .integer(1) }
        do {
            try writeWhole(file, stored.jsonText)
            return true
        } catch {
            return false
        }
    }
}
