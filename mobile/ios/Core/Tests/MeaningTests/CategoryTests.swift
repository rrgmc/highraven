import Meaning
import Testing

@Suite struct CategoryTests {
    private let categories = Categories(
        categories: [
            OwnCategory(id: 3, name: "Client work", colour: "#aa0000"), OwnCategory(id: 4, name: "Tools", colour: ""),
        ],
        projects: ["example/shop": 3, "example/old": 9])

    @Test func namesThem() {
        #expect(categories.name(of: 4) == "Tools")
        #expect(categories.name(of: 0) == "Uncategorized")
        #expect(categories.name(of: 9) == "", "one that is gone")
        #expect(categories.defaultName(for: "example/shop") == "Client work")
        #expect(categories.defaultName(for: "example/docs") == "Uncategorized")
    }

    /// Only what was put there by hand is the session's own.
    @Test func knowsWhatWasChosen() {
        #expect(SessionCategory(id: 3, source: .manual).chosen == 3)
        #expect(SessionCategory(id: 0, source: .manual).chosen == 0)
        #expect(SessionCategory(id: 3, source: .project).chosen == nil)
        #expect(SessionCategory().chosen == nil)
    }
}
