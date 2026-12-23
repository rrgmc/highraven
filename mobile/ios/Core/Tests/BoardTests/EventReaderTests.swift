import Testing

@testable import Board

@Suite struct EventReaderTests {
    private func read(_ text: String) throws -> [ServerEvent] {
        var reader = EventReader()
        return try text.utf8.compactMap { try reader.read($0) }
    }

    @Test func readsEventsAndTheirIds() throws {
        let events = try read(
            "event: reset\ndata: {}\n\nevent: notice\nid: 7\ndata: {\"id\":7}\n\nevent: activity\ndata: {}\n\n")
        #expect(
            events == [
                ServerEvent(name: "reset", data: "{}"),
                ServerEvent(name: "notice", data: "{\"id\":7}", id: "7"),
                ServerEvent(name: "activity", data: "{}", id: "7"),  // the last one still counts
            ])
    }

    @Test(arguments: ["\n", "\r\n", "\r"])
    func anyEndOfALineWillDo(_ end: String) throws {
        let text = "\u{feff}event: a\ndata: {\"title\":\"Büro 🐦\"}\n\n: still here\n\nevent: b\ndata: 2\n\n"
        let events = try read(text.replacing("\n", with: end))
        #expect(
            events == [
                ServerEvent(name: "a", data: "{\"title\":\"Büro 🐦\"}"), ServerEvent(name: "b", data: "2"),
            ])
    }

    @Test func dataOfSeveralLinesIsJoined() throws {
        #expect(
            try read("data: one\ndata\ndata:  two\n\n") == [ServerEvent(name: "message", data: "one\n\n two")])
    }

    @Test func commentsAndWhatIsNotFinishedSayNothing() throws {
        #expect(try read(": still here\n\n\n\nretry: 5\n\nevent: a\n\nevent: b\ndata: 1\n").isEmpty)
        // The name of an event without data is not that of the next.
        #expect(try read("event: a\n\ndata: 1\n\n") == [ServerEvent(name: "message", data: "1")])
    }

    @Test func anIdCanBeTakenBack() throws {
        #expect(try read("id: 5\ndata: 1\n\nid\ndata: 2\n\n").map(\.id) == ["5", ""])
        #expect(try read("id: 5\nid: 6\0\ndata: 1\n\n").map(\.id) == ["5"])
    }

    @Test func anEndlessEventEndsTheStream() throws {
        var reader = EventReader(longest: 100)
        let line = "data: " + String(repeating: "x", count: 60)
        for byte in (line + "\n").utf8 { _ = try reader.read(byte) }
        #expect(throws: EventReader.TooLong.self) {
            for byte in line.utf8 { _ = try reader.read(byte) }
        }
    }
}
