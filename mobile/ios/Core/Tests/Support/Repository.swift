import Foundation

/// The repository that this file is in. The tests run on the computer that built them.
public enum Repository {
    public static let folder = up(from: URL(filePath: #filePath), by: 6)

    /// The package `Core`.
    public static let core = up(from: URL(filePath: #filePath), by: 3)

    private static func up(from file: URL, by levels: Int) -> URL {
        (0..<levels).reduce(file) { url, _ in url.deletingLastPathComponent() }
    }
}

/// The files below `folder` with this extension, in a fixed order.
public func files(in folder: URL, withExtension type: String) -> [URL] {
    let found = FileManager.default.enumerator(at: folder, includingPropertiesForKeys: nil)
    return (found?.compactMap { $0 as? URL } ?? [])
        .filter { $0.pathExtension == type }
        .sorted { $0.path < $1.path }
}
