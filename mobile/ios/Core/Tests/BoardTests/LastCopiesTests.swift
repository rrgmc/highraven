import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite struct LastCopiesTests {
    @MainActor
    final class Paired {
        var all: Set<Fingerprint> = [fingerprint("1")]
    }

    private let folder = TestFolder()
    private let paired = Paired()
    private let copies: LastCopies
    private let at = time("2026-12-01T12:00:00Z")
    private var place: URL { folder.url.appending(path: "copies") }

    init() {
        copies = LastCopies(folder: folder.url.appending(path: "copies")) { [paired] in paired.all.contains($0) }
    }

    /// Every session of the shared cases comes back as it was.
    @Test func givesBackTheWholeBoard() async throws {
        let sessions = try SharedCases.of("session.json", keys: ["session"]).enumerated().map { index, one in
            Session(json: one.input.object("session").merging(["id": .text("claude:\(index)")]) { $1 })
        }
        #expect(sessions.count > 5)
        let mine = changed(Session(id: "claude:mine")) {
            $0.attention = SessionAttention(level: "asleep", note: "The vendor", since: at, isDimmed: true)
            $0.switches = ["starred"]
        }
        var looks = PillLooks()
        looks.choose(ChosenLook(field: "machine", value: "desk", look: PillLook(icon: "lucide:monitor")))
        let data = BoardData(
            sessions: sessions + [mine],
            categories: Categories(
                categories: [
                    OwnCategory(id: 3, name: "Client work", colour: "#aa0000"),
                    OwnCategory(id: 1, name: "Büro", colour: "#00aa00"),
                ], projects: ["a/b": 3]),
            accounts: [
                Account(
                    id: "a1", agent: "claude", name: "work",
                    places: [Account.Place(machine: "desk", place: "~/.claude-work")])
            ],
            forgeTroubles: ForgeTrouble.list(
                from: json(
                    """
                    {"troubles": [{"host": "github.com", "kind": "github", "owners": ["example"],
                                   "trouble": "rate_limited", "until": "2026-12-01T12:00:00Z"}]}
                    """)),
            looks: looks,
            attention: AttentionChoices(
                levels: [
                    AttentionChoice(id: "usual", name: "Usual", isDefault: true),
                    AttentionChoice(id: "asleep", name: "Asleep", about: "Tells of nothing.", icon: "lucide:moon"),
                ], switches: [AttentionChoice(id: "starred", name: "Starred")]))
        #expect(data.forgeTroubles.count == 1)
        await copies.write(LastCopy(at: at, data: data), of: fingerprint("1"))
        #expect(await copies.read(fingerprint("1")) == LastCopy(at: at, data: data))
        #expect(await copies.read(fingerprint("2")) == nil)
    }

    /// After the update of the app, until the collector answers.
    @Test func aCopyOfAnOlderAppHasNoLevels() async throws {
        let older = """
            {"at": "2026-12-01T12:00:00Z", "accounts": [], "troubles": [], "categories": {},
             "sessions": [{"id": "claude:1", "title": "One", "state": "needs_input"}]}
            """
        try FileManager.default.createDirectory(at: place, withIntermediateDirectories: true)
        try Data(older.utf8).write(to: place.appending(path: "\(fingerprint("1").text).json"))
        let data = try #require(await copies.read(fingerprint("1"))).data
        #expect(data.sessions.map(\.title) == ["One"] && data.attention.isEmpty)
        #expect(data.sessions[0].attention == nil && data.sessions[0].dependsOnMe)
    }

    @Test func theArchivedOnesAreNotOnDisk() async {
        let data = BoardData(archived: Session.list(from: json(#"{"sessions": [{"id": "claude:1"}]}"#)))
        await copies.write(LastCopy(at: at, data: data), of: fingerprint("1"))
        #expect(await copies.read(fingerprint("1"))?.data == BoardData())
    }

    @Test func goesWithItsCollector() async throws {
        let copy = LastCopy(at: at, data: BoardData())
        paired.all.insert(fingerprint("2"))
        await copies.write(copy, of: fingerprint("1"))
        await copies.write(copy, of: fingerprint("2"))
        paired.all.remove(fingerprint("1"))
        await copies.sweep()
        #expect(await copies.read(fingerprint("1")) == nil)
        #expect(try FileManager.default.contentsOfDirectory(atPath: place.path).count == 1)
        // A connection that ends after its collector was removed has nothing to leave behind.
        await copies.write(copy, of: fingerprint("1"))
        #expect(try FileManager.default.contentsOfDirectory(atPath: place.path).count == 1)
    }

    @Test func aBrokenCopyIsNone() async throws {
        await copies.write(LastCopy(at: at, data: BoardData()), of: fingerprint("1"))
        try Data(#"{"at": "#.utf8).write(to: place.appending(path: "\(fingerprint("1").text).json"))
        #expect(await copies.read(fingerprint("1")) == nil)
    }
}
