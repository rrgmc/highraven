import Foundation

/// The folder `tests/cases` of the repository, whose files the C++ and the Android tests run too.
public enum SharedCases {
    public static let folder = Repository.folder.appending(path: "tests/cases")

    /// Every file of cases, those of the folder `mobile` too.
    public static func files() -> [URL] {
        TestSupport.files(in: folder, withExtension: "json")
    }
}
