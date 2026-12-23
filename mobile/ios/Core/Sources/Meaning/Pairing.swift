import CryptoKit
import Foundation

// The arithmetic of pairing and what the collector answers (docs/protocol.md, "Pairing", which also
// says why it is like this). The random values and the proof are bytes that the caller makes.

public let pairingVersion = 1

/// Of the two random values, of the proof and of every hash, in bytes.
public let pairingSize = 32

/// Bytes as messages have them.
public func toHex(_ bytes: Data) -> String { hexText(bytes) }

/// Exactly `count` bytes in lower-case hexadecimal, or nil: a value has one way to be written.
public func fromHex(_ text: String, count: Int = pairingSize) -> Data? {
    let digits = Array(text.utf8)
    guard digits.count == count * 2, digits.allSatisfy({ hexDigit($0) != nil && !("A"..."F").contains($0) }) else {
        return nil
    }
    return Data((0..<count).map { (hexDigit(digits[2 * $0]) ?? 0) << 4 | (hexDigit(digits[2 * $0 + 1]) ?? 0) })
}

extension ClosedRange<Unicode.Scalar> {
    fileprivate func contains(_ byte: UInt8) -> Bool { contains(Unicode.Scalar(byte)) }
}

/// Which key a collector has, and so which collector it is: the SHA-256 of the public key's
/// SubjectPublicKeyInfo, as 64 lower-case hexadecimal digits.
public struct Fingerprint: Hashable, Sendable, CustomStringConvertible {
    public let text: String
    public let bytes: Data

    public init(publicKey subjectPublicKeyInfo: Data) {
        bytes = Data(SHA256.hash(data: subjectPublicKeyInfo))
        text = toHex(bytes)
    }

    public init?(text: String) {
        guard let bytes = fromHex(text) else { return nil }
        self.bytes = bytes
        self.text = text
    }

    public var description: String { text }
}

/// Stands in for a key of this device, for one pairing: whoever can show the proof is the device that
/// the number was about.
public func machineKey(proof: Data) -> Data { hash("highraven pairing 1: machine key", [proof]) }

/// Fixes the device's random value without showing it.
public func pairingCommitment(machineName: String, machineKey: Data, machineRandom: Data) -> Data {
    hash("highraven pairing 1: commitment", [Data(machineName.utf8), machineKey, machineRandom])
}

/// The six digits that both sides show, such as "042317". The fingerprint is that of the key that the
/// connection has shown.
public func pairingNumber(
    collector: Fingerprint, collectorName: String, machineName: String, machineKey: Data, machineRandom: Data,
    collectorRandom: Data
) -> String {
    let hash = hash(
        "highraven pairing 1: number",
        [
            collector.bytes, Data(collectorName.utf8), Data(machineName.utf8), machineKey, machineRandom,
            collectorRandom,
        ])
    let number = hash.prefix(8).reduce(UInt64(0)) { $0 << 8 | UInt64($1) }
    return digits(Int(number % 1_000_000), 6)
}

// Each part comes after its size, so no two lists of parts make the same bytes.
private func hash(_ label: String, _ parts: [Data]) -> Data {
    var hash = SHA256()
    for part in [Data(label.utf8)] + parts {
        withUnsafeBytes(of: UInt32(part.count).bigEndian) { hash.update(bufferPointer: $0) }
        hash.update(data: part)
    }
    return Data(hash.finalize())
}

/// The collector's answer to `start`.
public struct PairingStarted: Hashable, Sendable {
    public let id: String
    public let collectorName: String
    public let collectorRandom: Data

    /// Nil when it is malformed, or has a name that may not be shown beside the number.
    public init?(json: JSONObject) {
        id = json.text("id")
        collectorName = json.text("name")
        guard !id.isEmpty, isShownName(collectorName), let random = fromHex(json.text("random")) else { return nil }
        collectorRandom = random
    }
}

/// Whether the answer to `reveal` or `status` says that the collector's user clicked Allow.
public func isPairingAllowed(_ answer: JSONObject) -> Bool { answer.text("state") == "allowed" }

/// The collector's answer to `collect`.
public enum PairingCollected: Hashable, Sendable {
    /// This device's one token.
    case viewer(token: String)
    /// From a collector that does not know viewers and took this device for a computer. The token is
    /// good for one thing: to remove itself again, with `DELETE /machines/this`.
    case tooOld(uiToken: String)

    /// Nil when it has neither.
    public init?(json: JSONObject) {
        let viewer = json.text("viewer_token")
        let ui = json.text("ui_token")
        if isToken(viewer, "hrv_") {
            self = .viewer(token: viewer)
        } else if isToken(ui, "hru_") {
            self = .tooOld(uiToken: ui)
        } else {
            return nil
        }
    }
}

/// Never the token, in a log or anywhere else.
extension PairingCollected: CustomStringConvertible, CustomDebugStringConvertible, CustomReflectable {
    public var description: String {
        switch self {
        case .viewer: "viewer"
        case .tooOld: "tooOld"
        }
    }

    public var debugDescription: String { description }

    public var customMirror: Mirror { Mirror(self, children: []) }
}

private func isToken(_ text: String, _ start: String) -> Bool {
    text.utf8.count == 47 && text.utf8.starts(with: start.utf8)
        && text.utf8.dropFirst(4).allSatisfy { isLetter($0) || isDigit($0) || "_-".utf8.contains($0) }
}
