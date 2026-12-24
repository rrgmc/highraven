import Foundation
import Meaning
import Observation

/// What was chosen for the whole app on this device, in one file. Without the file, or with a damaged one,
/// the defaults.
@MainActor
@Observable
public final class AppSettings {
    /// Of every list of sessions, from before there were session layouts. Only `LayoutList.convert` reads them,
    /// and they stay in the file for an older version.
    public private(set) var symbols = SymbolLook()
    public private(set) var board = BoardChoice()
    /// A wide window has the details of a session beside its list, not over it.
    public private(set) var hasDetailsBeside = false

    @ObservationIgnored private let file: URL
    /// As it was read. What only a newer version knows of it is written back.
    @ObservationIgnored private var stored: JSONObject = [:]

    public init(file: URL) {
        self.file = file
    }

    /// Once, before anything shows.
    public func load() {
        if case .text(let text) = StoredText(file) { stored = jsonObject(of: text) ?? [:] }
        symbols = SymbolChoice(json: stored).over(SymbolLook())
        board = BoardChoice(json: stored.object("board"))
        hasDetailsBeside = stored.flag("details_beside")
    }

    var isStored: Bool { FileManager.default.fileExists(atPath: file.path) }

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
    public func change(hasDetailsBeside isBeside: Bool) -> Bool {
        hasDetailsBeside = isBeside
        stored["details_beside"] = .bool(isBeside)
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
