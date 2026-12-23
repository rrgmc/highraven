import Board
import Foundation
import Meaning
import Security
import Testing

/// Here and not with the tests of `Core`, as those run on a Mac, whose Keychain is that of a person.
@MainActor
@Suite(.serialized) struct KeychainTests {
    private let service = "com.rangelreale.highraven.tests"
    private let keychain = Keychain(service: "com.rangelreale.highraven.tests")
    private let home = Fingerprint(publicKey: Data("home".utf8))
    private let desk = Fingerprint(publicKey: Data("desk".utf8))

    init() throws { try keychain.removeAll(but: []) }

    @Test func keepsATokenForEachCollector() throws {
        #expect(keychain.token(of: home) == nil)
        try keychain.keep(Token("one"), of: home)
        try keychain.keep(Token("two"), of: desk)
        try keychain.keep(Token("three"), of: home)
        #expect(keychain.token(of: home) == Token("three"))
        #expect(keychain.token(of: desk) == Token("two"))
        try keychain.remove(of: home)
        try keychain.remove(of: home)
        #expect(keychain.token(of: home) == nil)
        try keychain.removeAll(but: [desk])
        #expect(keychain.token(of: desk) == Token("two"))
        try keychain.removeAll(but: [])
        #expect(keychain.token(of: desk) == nil)
    }

    @Test func aTokenStaysOnThisDevice() throws {
        try keychain.keep(Token("one"), of: home)
        let query: [CFString: Any] = [
            kSecClass: kSecClassGenericPassword, kSecAttrService: service, kSecReturnAttributes: true,
        ]
        var found: CFTypeRef?
        #expect(SecItemCopyMatching(query as CFDictionary, &found) == errSecSuccess)
        let entry = try #require(found as? [CFString: Any])
        #expect(entry[kSecAttrAccessible] as? String == kSecAttrAccessibleWhenUnlockedThisDeviceOnly as String)
        #expect(entry[kSecAttrSynchronizable] as? Bool != true)
        try keychain.removeAll(but: [])
    }

    /// What an app that was deleted left behind.
    @Test func aNewInstallationBeginsWithoutTokens() throws {
        try keychain.keep(Token("old"), of: home)
        let file = URL.temporaryDirectory.appending(path: "\(UUID().uuidString).json")
        CollectorList(file: file, tokens: keychain).load()
        #expect(keychain.token(of: home) == nil)
    }
}
