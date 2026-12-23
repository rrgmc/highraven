import Foundation
import TestSupport
import Testing

@Suite struct SharedCasesTests {
    @Test func theFolderIsTheRepositorys() {
        #expect(FileManager.default.fileExists(atPath: Repository.folder.appending(path: "CMakeLists.txt").path))
        #expect(!SharedCases.files().isEmpty)
    }

    @Test(arguments: SharedCases.files())
    func aFileHasCases(_ file: URL) throws {
        let content = try JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? [String: Any]
        let cases = try #require(content?["cases"] as? [Any])
        #expect(!cases.isEmpty)
    }
}
