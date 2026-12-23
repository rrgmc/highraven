import Foundation

/// What the QR code of a collector says: where it is, and which key it has (docs/protocol.md, "The
/// pairing link"). It holds no secret, and proves nothing about this device.
public struct PairingLink: Hashable, Sendable {
    /// Addresses, never names, the likeliest first.
    public var hosts: [String]
    public var port: Int
    /// To show before the collector has said its name.
    public var name: String
    public var fingerprint: Fingerprint

    public init(hosts: [String], port: Int, name: String, fingerprint: Fingerprint) {
        self.hosts = hosts
        self.port = port
        self.name = name
        self.fingerprint = fingerprint
    }
}

public enum ReadLink: Hashable, Sendable {
    case read(PairingLink)
    /// Also one with a mistake in it.
    case notALink
    /// This app has to be updated.
    case otherVersion
}

private let linkVersion = 1
private let longestLink = 2048
private let mostHosts = 8
private let scheme = "highraven:"
private let start = "pair?"
private let knownKeys: Set = ["v", "host", "port", "name", "key"]

public func readPairingLink(_ text: String) -> ReadLink {
    // What may stand in the query of a link (RFC 3986), with "%" for the rest.
    let isOfALink = text.utf8.allSatisfy { isLetter($0) || isDigit($0) || "-._~!$&'()*+,;=:@/?%".utf8.contains($0) }
    guard text.utf8.count <= longestLink, isOfALink, areSame(String(text.prefix(scheme.count)), scheme),
        text.dropFirst(scheme.count).hasPrefix(start)
    else { return .notALink }
    var values: [String: String] = [:]
    for part in text.dropFirst(scheme.count + start.count).split(separator: "&") {
        let pair = part.split(separator: "=", maxSplits: 1, omittingEmptySubsequences: false).map(String.init)
        guard knownKeys.contains(pair[0]) else { continue }  // of a later version, or nothing at all
        guard pair.count == 2, values[pair[0]] == nil else { return .notALink }
        values[pair[0]] = pair[1]
    }
    // First, as another version may write the rest in another way.
    guard let version = number(values["v"], atMost: 99_999) else { return .notALink }
    guard version == linkVersion else { return .otherVersion }
    return link(of: values).map(ReadLink.read) ?? .notALink
}

private func link(of values: [String: String]) -> PairingLink? {
    guard
        let hosts = values["host"].flatMap(percentDecoded)?
            .split(separator: ",", omittingEmptySubsequences: false).map(String.init),
        hosts.count <= mostHosts, hosts.allSatisfy(leadsToAnother), let port = number(values["port"], atMost: 65_535),
        let name = values["name"].flatMap(percentDecoded), isShownName(name),
        let fingerprint = values["key"].flatMap(Fingerprint.init(text:))
    else { return nil }
    return PairingLink(hosts: hosts, port: port, name: name, fingerprint: fingerprint)
}

/// Digits alone, with no zero before them.
private func number(_ text: String?, atMost largest: Int) -> Int? {
    guard let text, (1...5).contains(text.utf8.count), text.utf8.allSatisfy(isDigit), !text.hasPrefix("0"),
        let number = Int(text), number <= largest
    else { return nil }
    return number
}

/// Nil when a "%" has no two digits after it, when the bytes are no UTF-8, and for what is not ASCII.
func percentDecoded(_ text: String) -> String? {
    var bytes: [UInt8] = []
    var rest = Array(text.utf8)[...]
    while let byte = rest.popFirst() {
        guard byte < 0x80 else { return nil }
        guard byte == UInt8(ascii: "%") else {
            bytes.append(byte)
            continue
        }
        guard let high = rest.popFirst().flatMap(hexDigit), let low = rest.popFirst().flatMap(hexDigit) else {
            return nil
        }
        bytes.append(high << 4 | low)
    }
    // Decoding repairs what is no UTF-8, which then has other bytes.
    let decoded = String(decoding: bytes, as: UTF8.self)
    return decoded.utf8.elementsEqual(bytes) ? decoded : nil
}

/// An address of the internet: 4 bytes, or 16.
public struct LiteralAddress: Hashable, Sendable {
    public let bytes: [UInt8]

    public var isIPv6: Bool { bytes.count == 16 }

    /// The address that a text writes out, or nil for a name and for what is neither. It never asks the
    /// network. IPv6 has no brackets and no zone, and IPv4 no zero before a number.
    public init?(_ text: String) {
        if text.utf8.contains(UInt8(ascii: ":")) {
            var bytes = [UInt8](repeating: 0, count: 16)
            guard text.utf8.allSatisfy({ hexDigit($0) != nil || ":.".utf8.contains($0) }),
                inet_pton(AF_INET6, text, &bytes) == 1,
                // IPv4 written as IPv6 is no address to connect to.
                !bytes.starts(with: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff])
            else { return nil }
            self.bytes = bytes
        } else {
            let numbers = text.split(separator: ".", omittingEmptySubsequences: false)
            // Only a number that is written in the one way is the same again.
            bytes = numbers.compactMap { number in UInt8(number).flatMap { String($0) == number ? $0 : nil } }
            guard numbers.count == 4, bytes.count == 4 else { return nil }
        }
    }

    /// Not this device, not only its own cable, not a group and not everybody.
    var leadsToAnother: Bool {
        if isIPv6 {
            let isThisDevice = bytes.dropLast().allSatisfy { $0 == 0 } && bytes[15] <= 1
            return !isThisDevice && !(bytes[0] == 0xfe && bytes[1] & 0xc0 == 0x80) && bytes[0] != 0xff
        }
        return bytes[0] != 0 && bytes[0] != 127 && !(bytes[0] == 169 && bytes[1] == 254)
            && !(224...239).contains(bytes[0]) && bytes != [255, 255, 255, 255]
    }
}

private func leadsToAnother(_ host: String) -> Bool { LiteralAddress(host)?.leadsToAnother ?? false }
