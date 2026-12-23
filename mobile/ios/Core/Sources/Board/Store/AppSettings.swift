import Foundation
import Meaning
import Observation

/// What was chosen for the whole app on this device, in one file. Without the file, or with a damaged one,
/// the defaults.
@MainActor
@Observable
public final class AppSettings {
    /// Of every list of sessions that has no choice of its own.
    public private(set) var symbols = SymbolLook()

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
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(symbols look: SymbolLook) -> Bool {
        symbols = look
        if stored["version"] == nil { stored["version"] = .integer(1) }
        SymbolChoice(state: look.state, status: look.status).write(to: &stored)
        do {
            try writeWhole(file, stored.jsonText)
            return true
        } catch {
            return false
        }
    }
}
