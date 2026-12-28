import Foundation
import Meaning
import Testing

@testable import Board

@MainActor
@Suite struct CollectorListTests {
    private let folder = TestFolder()
    private let tokens = MemoryTokens()
    private var file: URL { folder.url.appending(path: "deep/collectors.json") }

    private func open() -> CollectorList {
        let list = CollectorList(file: file, tokens: tokens)
        list.load()
        return list
    }

    private func write(_ text: String) throws {
        try FileManager.default.createDirectory(
            at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data(text.utf8).write(to: file)
    }

    @Test func keepsWhatItWasGiven() throws {
        let list = open()
        #expect(list.state == Collectors(isLoaded: true))
        try list.add(newlyPaired("1", "Home"))
        try list.add(newlyPaired("2", "Laptop"))
        #expect(list.state.shown?.name == "Home")  // the first one, until another is chosen
        list.show(fingerprint("2"))
        list.end(fingerprint("1"), .moved(to: NamedCollector(name: "Desk", fingerprint: fingerprint("3"))))
        #expect(open().state == list.state)
        #expect(open().state.shown?.name == "Laptop")
        #expect(open().state.shown?.token == newlyPaired("2", "").token)
        let there = try FileManager.default.contentsOfDirectory(atPath: file.deletingLastPathComponent().path)
        #expect(there == ["collectors.json"])
    }

    @Test func noTokenIsInTheFile() throws {
        try open().add(newlyPaired("1", "Home"))
        let text = try String(contentsOf: file, encoding: .utf8)
        #expect(!text.contains("hrv_"))
        #expect(!text.replacing(fingerprint("1").text, with: "").contains(String(repeating: "1", count: 43)))
    }

    /// The Keychain can outlive the app (docs/platforms.md, "iOS").
    @Test func aNewInstallationDeletesTheTokensOfAnOldOne() throws {
        try open().add(newlyPaired("1", "Home"))
        #expect(tokens.tokens.count == 1)
        try FileManager.default.removeItem(at: file)
        #expect(open().state.all.isEmpty)
        #expect(tokens.tokens.isEmpty)
    }

    @Test func aTokenOfNobodyGoesAtTheStart() throws {
        try open().add(newlyPaired("1", "Home"))
        tokens.tokens[fingerprint("7")] = Token("hrv_left")
        #expect(open().state.shown?.needsPairing == false)
        #expect(tokens.tokens.keys.map(\.self) == [fingerprint("1")])
    }

    /// The tokens stay, as they may still be good.
    @Test(arguments: ["", "hello", "[]"])
    func aFileThatMakesNoSenseIsNone(_ text: String) throws {
        tokens.tokens[fingerprint("1")] = Token("hrv_1")
        try write(text)
        #expect(open().state == Collectors(isLoaded: true))
        #expect(tokens.tokens.count == 1)
    }

    @Test func anEntryThatMakesNoSenseIsLeftOut() throws {
        try write(#"{"collectors": [{"fingerprint": "x"}, 5]}"#)
        #expect(open().state == Collectors(isLoaded: true))
    }

    @Test func aTokenThatCannotBeReadNowIsReadLater() throws {
        try open().add(newlyPaired("1", "Home"))
        tokens.isLocked = true
        let list = open()
        #expect(list.state.shown?.needsPairing == true)
        list.readWhatIsMissing()
        #expect(list.state.shown?.token == nil)
        tokens.isLocked = false
        var changes = 0
        list.onChange { changes += 1 }
        list.readWhatIsMissing()
        #expect(list.state.shown?.needsPairing == false)
        list.readWhatIsMissing()
        #expect(changes == 1)
    }

    @Test func aFileThatCannotBeReadNowIsReadLater() throws {
        try open().add(newlyPaired("1", "Home"))
        let path = file.path
        try FileManager.default.setAttributes([.posixPermissions: 0], ofItemAtPath: path)
        let list = open()
        #expect(list.state == Collectors(isLoaded: true))
        #expect(tokens.tokens.count == 1)
        #expect(throws: (any Error).self) { try list.add(newlyPaired("2", "Desk")) }
        try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: path)
        list.readWhatIsMissing()
        #expect(list.state.all.map(\.name) == ["Home"])
    }

    @Test func aNewPrimaryTakesThePlaceOfTheOneThatNamedIt() throws {
        let list = open()
        try list.add(newlyPaired("1", "Home"))
        try list.add(newlyPaired("2", "Desk"))
        list.end(fingerprint("1"), .moved(to: NamedCollector(name: "Laptop", fingerprint: fingerprint("3"))))
        try list.add(newlyPaired("3", "Laptop"))
        #expect(list.state.all.map(\.name) == ["Desk", "Laptop"])
        #expect(list.state.shown?.name == "Laptop")
        #expect(tokens.tokens[fingerprint("1")] == nil)
    }

    @Test func pairingAgainKeepsThePlace() throws {
        let list = open()
        try list.add(newlyPaired("1", "Home"))
        try list.add(newlyPaired("2", "Desk"))
        list.end(fingerprint("1"), .removed)
        try list.add(newlyPaired("1", "Home again"))
        #expect(list.state.all.map(\.name) == ["Home again", "Desk"])
        #expect(list.state.shown?.ended == nil)
    }

    @Test func whereItAnsweredComesFirst() throws {
        let list = open()
        try list.add(newlyPaired("1", "Home"))
        let old = try #require(list.state.shown).addresses
        let new = (0..<9).map { Address(host: "198.51.100.\($0)", port: 1) }
        list.addAddresses([new[0]] + old, of: fingerprint("1"))
        #expect(list.state.shown?.addresses == [new[0]] + old)
        list.addAddresses(new, of: fingerprint("1"))
        // The link alone names the others, so they push out none of those that are known.
        #expect(list.state.shown?.addresses == [new[0]] + old + new[1..<7])
        list.addAddresses((0..<8).map { Address(host: "203.0.113.\($0)", port: 1) }, of: fingerprint("1"))
        #expect(list.state.shown?.addresses == [Address(host: "203.0.113.0", port: 1), new[0]] + old + new[1..<6])
    }

    @Test func removingTakesTheTokenAndShowsAnother() throws {
        let list = open()
        try list.add(newlyPaired("1", "Home"))
        try list.add(newlyPaired("2", "Desk"))
        try list.remove(fingerprint("1"))
        #expect(list.state.shown?.name == "Desk")
        #expect(tokens.tokens[fingerprint("1")] == nil)
        try list.remove(fingerprint("2"))
        #expect(open().state == Collectors(isLoaded: true))
        #expect(tokens.tokens.isEmpty)
    }

    @Test func aFailedWriteChangesNothingVital() throws {
        let list = open()
        try list.add(newlyPaired("1", "Home"))
        let before = list.state
        tokens.isFull = true
        #expect(throws: (any Error).self) { try list.add(newlyPaired("2", "Desk")) }
        tokens.isFull = false
        try FileManager.default.removeItem(at: file)
        try FileManager.default.createDirectory(
            at: file.appending(path: "in the way"), withIntermediateDirectories: true)
        #expect(throws: (any Error).self) { try list.add(newlyPaired("2", "Desk")) }
        #expect(throws: (any Error).self) { try list.remove(fingerprint("1")) }
        #expect(list.state == before)
        #expect(tokens.tokens.keys.map(\.self) == [fingerprint("1")])
        // What the collector says still counts, for as long as the app runs.
        list.end(fingerprint("1"), .removed)
        #expect(list.state.shown?.ended == .removed)
    }

    @Test func theFolderIsLeftOutOfBackups() throws {
        let made = try storageFolder(in: folder.url)
        let values = try made.resourceValues(forKeys: [.isExcludedFromBackupKey])
        #expect(values.isExcludedFromBackup == true)
    }
}
