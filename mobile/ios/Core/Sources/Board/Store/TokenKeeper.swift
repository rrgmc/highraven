import Foundation
import Meaning
import Security

/// Where the tokens are, by the key of their collector.
@MainActor
public protocol TokenKeeper {
    /// Nil when there is none, or when it cannot be read now.
    func token(of collector: Fingerprint) -> Token?
    /// Takes the place of the one there is.
    func keep(_ token: Token, of collector: Fingerprint) throws
    func remove(of collector: Fingerprint) throws
    /// Removes those of every other collector.
    func removeAll(but collectors: Set<Fingerprint>) throws
}

/// The Keychain of this device. What is in it can only be read while the device is unlocked, and
/// goes to no other device: neither with a backup nor with iCloud.
///
/// It can outlive the app, so `CollectorList` takes away what belongs to no collector.
public struct Keychain: TokenKeeper {
    public struct Failed: Error {
        public let status: OSStatus
    }

    private let service: String

    public init(service: String = "com.rangelreale.highraven.tokens") {
        self.service = service
    }

    public func token(of collector: Fingerprint) -> Token? {
        var found: CFTypeRef?
        let query = entry(of: collector).merging([kSecReturnData: true, kSecMatchLimit: kSecMatchLimitOne]) { $1 }
        guard SecItemCopyMatching(query as CFDictionary, &found) == errSecSuccess, let bytes = found as? Data else {
            return nil
        }
        return Token(String(decoding: bytes, as: UTF8.self))
    }

    public func keep(_ token: Token, of collector: Fingerprint) throws {
        let content: [CFString: Any] = [
            kSecValueData: Data(token.text.utf8),
            kSecAttrAccessible: kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
        ]
        let status = SecItemUpdate(entry(of: collector) as CFDictionary, content as CFDictionary)
        guard status == errSecItemNotFound else { return try check(status) }
        try check(SecItemAdd(entry(of: collector).merging(content) { $1 } as CFDictionary, nil))
    }

    public func remove(of collector: Fingerprint) throws {
        try delete(entry(of: collector))
    }

    public func removeAll(but collectors: Set<Fingerprint>) throws {
        var found: CFTypeRef?
        let query = all.merging([kSecReturnAttributes: true, kSecMatchLimit: kSecMatchLimitAll]) { $1 }
        let status = SecItemCopyMatching(query as CFDictionary, &found)
        if status == errSecItemNotFound { return }
        try check(status)
        for entry in found as? [[CFString: Any]] ?? [] {
            guard let account = entry[kSecAttrAccount] as? String,
                !collectors.contains(where: { $0.text == account })
            else { continue }
            try delete(all.merging([kSecAttrAccount: account]) { $1 })
        }
    }

    private var all: [CFString: Any] {
        [kSecClass: kSecClassGenericPassword, kSecAttrService: service, kSecAttrSynchronizable: false]
    }

    private func entry(of collector: Fingerprint) -> [CFString: Any] {
        all.merging([kSecAttrAccount: collector.text]) { $1 }
    }

    private func delete(_ query: [CFString: Any]) throws {
        let status = SecItemDelete(query as CFDictionary)
        if status != errSecItemNotFound { try check(status) }
    }

    private func check(_ status: OSStatus) throws {
        if status != errSecSuccess { throw Failed(status: status) }
    }
}
