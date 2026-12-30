import Foundation
import Meaning

/// The app's own folder for what a collector has said. It is left out of backups, on this device and
/// in iCloud, with everything in it.
public func storageFolder(in parent: URL = .applicationSupportDirectory) throws -> URL {
    var folder = parent.appending(path: "HighRaven", directoryHint: .isDirectory)
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    var values = URLResourceValues()
    values.isExcludedFromBackup = true
    try folder.setResourceValues(values)
    return folder
}

/// Leaves either the old file or the whole new one, whenever it is interrupted.
func writeWhole(_ file: URL, _ text: String, _ protection: Data.WritingOptions = []) throws {
    try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
    try Data(text.utf8).write(to: file, options: protection.union(.atomic))
}

/// What there is in a file that may not be there.
enum StoredText {
    case text(Data)
    case nothing
    /// It is there, and cannot be read now.
    case unreadable

    init(_ file: URL) {
        do {
            self = .text(try Data(contentsOf: file))
        } catch CocoaError.fileReadNoSuchFile {
            self = .nothing
        } catch {
            self = .unreadable
        }
    }
}

/// A file of the user's own work, which is never lost. One that only a newer version understands is not written
/// over, and a damaged one is set aside at the first change.
struct KeptFile {
    private enum Stored {
        case good
        case damaged
        case notForUs
    }

    let url: URL
    private var stored = Stored.good

    init(_ url: URL) { self.url = url }

    var exists: Bool { FileManager.default.fileExists(atPath: url.path) }

    /// Nil when it is not there, or of no use here. `version` is the newest one that is known here.
    mutating func read(version: Int, isUsable: (JSONObject) -> Bool) -> JSONObject? {
        switch StoredText(url) {
        case .nothing: break
        case .unreadable: stored = .notForUs
        case .text(let data):
            let json = jsonObject(of: data)
            if let json, isUsable(json) { return json }
            stored = (json?.integer("version") ?? 0) > version ? .notForUs : .damaged
        }
        return nil
    }

    /// False when it could not be written.
    mutating func write(_ json: JSONObject) -> Bool {
        if stored == .notForUs { return false }
        do {
            if stored == .damaged {
                let aside = url.appendingPathExtension("broken")
                try? FileManager.default.removeItem(at: aside)
                try FileManager.default.moveItem(at: url, to: aside)
                stored = .good
            }
            try writeWhole(url, json.jsonText)
            return true
        } catch {
            return false
        }
    }
}

extension JSONObject {
    /// Whether it has a list here of nothing but objects: another element would be lost when the file is
    /// written again.
    func hasObjects(_ key: String) -> Bool {
        guard case .list(let all) = self[key] else { return false }
        return all.allSatisfy { if case .object = $0 { true } else { false } }
    }
}
