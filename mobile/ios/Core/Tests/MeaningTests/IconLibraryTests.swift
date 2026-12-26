import Foundation
import Meaning
import TestSupport
import Testing

/// The icon set as the app will have it.
@Suite struct IconLibraryTests {
    /// Read once, as it is large.
    static let library = Result {
        IconLibrary(tsv: try Data(contentsOf: Repository.folder.appending(path: "resources/icons/icons.tsv")))
    }

    @Test func everyIconIsRead() throws {
        let library = try Self.library.get()
        #expect(library.all.count > 5000)
        #expect(Set(library.all.map(\.id)).count == library.all.count)
        #expect(library.all.allSatisfy { !$0.title.isEmpty && [0, 6].contains($0.color.count) })
        let claude = try #require(library.icon("brand:claude"))
        #expect(claude.title == "Claude" && claude.color == "D97757" && claude.lines.isEmpty && !claude.fill.isEmpty)
        #expect(library.all.contains { $0.isEvenOdd })
    }

    /// As on the desktop (tests/ui/tst_pilllooks.cpp).
    @Test func theSearch() throws {
        let library = try Self.library.get()
        func ids(_ text: String) -> [String] { library.search(text).map(\.id) }
        #expect(ids("claude").contains("brand:claude"))
        #expect(ids("openai").contains("brand:openai"), "by another name of it")
        #expect(ids("square  terminal").contains("lucide:square-terminal"))
        #expect(ids("Laptop").first == "lucide:laptop")
        #expect(!library.search("git").contains { $0.title == "Digital Ocean" }, "only the start of a word")
        #expect(library.search(" ").count == library.all.count)
        #expect(library.search("no such icon").isEmpty)
        #expect(library.icon("later:thing") == nil)
    }
}
