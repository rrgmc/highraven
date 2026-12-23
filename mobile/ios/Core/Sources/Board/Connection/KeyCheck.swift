import Foundation
import Meaning
import Security
import os

/// Takes one key, whatever its certificate says about names, dates and who signed it, and refuses
/// every other in the handshake, before anything is sent. Without an expected one it takes the first
/// that it meets, and only that one from then on.
final class KeyCheck: NSObject, URLSessionTaskDelegate, Sendable {
    private struct Known {
        var key: Fingerprint?
        /// Where another key was met last, as "host:port".
        var strangers: Set<String> = []
    }

    let takesFirst: Bool
    private let known: OSAllocatedUnfairLock<Known>

    init(expected: Fingerprint?) {
        takesFirst = expected == nil
        known = OSAllocatedUnfairLock(initialState: Known(key: expected))
    }

    /// Nil until a server was met, without an expected key.
    var key: Fingerprint? { known.withLock { $0.key } }

    /// Whether what answered there last has another key. `URLSession` says only "cancelled" for that.
    func hasRefused(_ address: Address) -> Bool {
        known.withLock { $0.strangers.contains(Self.place(address.host, address.port)) }
    }

    func isRight(_ found: Fingerprint?, at host: String, _ port: Int) -> Bool {
        known.withLock { known in
            if known.key == nil { known.key = found }
            let isRight = found != nil && found == known.key
            if isRight {
                known.strangers.remove(Self.place(host, port))
            } else {
                known.strangers.insert(Self.place(host, port))
            }
            return isRight
        }
    }

    private static func place(_ host: String, _ port: Int) -> String {
        // The system may write an address of IPv6 in another way than a person did.
        let bare = host.trimmingCharacters(in: CharacterSet(charactersIn: "[]")).lowercased()
        return "\(LiteralAddress(bare).map { toHex(Data($0.bytes)) } ?? bare):\(port)"
    }

    private func answer(
        to challenge: URLAuthenticationChallenge
    ) -> (URLSession.AuthChallengeDisposition, URLCredential?) {
        let space = challenge.protectionSpace
        guard space.authenticationMethod == NSURLAuthenticationMethodServerTrust, let trust = space.serverTrust else {
            return (.rejectProtectionSpace, nil)  // this device shows nothing but its token
        }
        let found = publicKeyInfo(of: trust).map(Fingerprint.init(publicKey:))
        guard isRight(found, at: space.host, space.port) else { return (.cancelAuthenticationChallenge, nil) }
        return (.useCredential, URLCredential(trust: trust))
    }

    // The system asks in one of two places, and which one depends on how a request was made:
    // `bytes(for:)` asks only the second. Where it finds no answer it judges the certificate by itself.

    func urlSession(
        _ session: URLSession, didReceive challenge: URLAuthenticationChallenge
    ) async -> (URLSession.AuthChallengeDisposition, URLCredential?) {
        answer(to: challenge)
    }

    func urlSession(
        _ session: URLSession, task: URLSessionTask, didReceive challenge: URLAuthenticationChallenge
    ) async -> (URLSession.AuthChallengeDisposition, URLCredential?) {
        answer(to: challenge)
    }

    /// A collector never sends one elsewhere, so none is followed.
    func urlSession(
        _ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
        newRequest request: URLRequest
    ) async -> URLRequest? {
        nil
    }
}

private func publicKeyInfo(of trust: SecTrust) -> Data? {
    (SecTrustCopyCertificateChain(trust) as? [SecCertificate])?.first.flatMap {
        publicKeyInfo(ofCertificate: SecCertificateCopyData($0) as Data)
    }
}

/// The whole SubjectPublicKeyInfo, which the fingerprint is made of. It is the seventh field of a
/// certificate's body, as `SecKeyCopyExternalRepresentation` gives the key without what is around it.
func publicKeyInfo(ofCertificate der: Data) -> Data? {
    let der = [UInt8](der)
    guard let whole = elements(of: der, in: der.indices)?.first,
        let body = elements(of: der, in: whole.contents)?.first,
        // version, serial number, algorithm, issuer, validity, subject, key
        let fields = elements(of: der, in: body.contents), fields.count > 6, der[fields[0].all.lowerBound] == 0xa0
    else { return nil }
    return Data(der[fields[6].all])
}

private struct Element {
    /// With its header.
    var all: Range<Int>
    var contents: Range<Int>
}

/// The DER elements in a range. Nil when one goes beyond it.
private func elements(of der: [UInt8], in range: Range<Int>) -> [Element]? {
    var found: [Element] = []
    var at = range.lowerBound
    while at < range.upperBound {
        let start = at
        guard at + 2 <= range.upperBound else { return nil }
        var size = Int(der[at + 1])
        at += 2
        if size & 0x80 != 0 {
            let count = size & 0x7f
            guard (1...4).contains(count), at + count <= range.upperBound else { return nil }
            size = der[at..<at + count].reduce(0) { $0 << 8 | Int($1) }
            at += count
        }
        guard size <= range.upperBound - at else { return nil }
        found.append(Element(all: start..<at + size, contents: at..<at + size))
        at += size
    }
    return found
}
