import Testing

@testable import Meaning

@Suite struct LettersTests {
    @Test func oneLetterInAnyCase() {
        for (a, b) in [
            ("Straße", "STRAßE"), ("ÉCOLE", "école"), ("ΣΊΣΥΦΟΣ", "σίσυφοσ"), ("σ", "ς"), ("İi", "İI"), ("ſ", "S"),
        ] {
            #expect(areSame(a, b), "\(a) \(b)")
        }
        // Two ways to write "é" are two texts, as for the collector.
        for (a, b) in [("ß", "ss"), ("e", "é"), ("\u{e9}", "e\u{301}"), ("I", "ı ")] {
            #expect(!areSame(a, b), "\(a) \(b)")
        }
    }

    @Test func aTextInAnother() {
        let text = Letters(ignoringCase: "Größe ändern")
        #expect(text.contains(Letters(ignoringCase: "ÖSSE")) == false)
        #expect(text.firstPlace(of: Letters(ignoringCase: "ÄND")) == 8)
        #expect(text.contains(Letters("")))
        #expect(!Letters("ab").contains(Letters("abc")))
    }

    /// Two groups whose names look the same are two, as on the desktop.
    @Test func groupsGoByTheirExactLetters() {
        let sessions = ["\u{e9}", "e\u{301}"].map { project in
            var session = Session(id: "claude:\(project.unicodeScalars.count)")
            session.project = project
            return session
        }
        let list = SessionList(
            sessions, categories: Categories(), settings: SessionListSettings(), now: Instant(milliseconds: 1))
        #expect(list.rows.map(\.id) == ["/project=e%CC%81", "claude:2", "/project=%C3%A9", "claude:1"])
    }
}
