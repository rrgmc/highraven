import Foundation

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
