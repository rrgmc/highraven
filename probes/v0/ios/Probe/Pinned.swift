import CryptoKit
import Foundation
import Network
import Security

/// SHA-256 of the key's SubjectPublicKeyInfo, as src/secure/Fingerprint computes it.
///
/// `SecKeyCopyExternalRepresentation` gives an RSA key without the SubjectPublicKeyInfo around it, so
/// that is taken from the certificate itself: it is the seventh field of the certificate's body.
func fingerprint(of certificate: SecCertificate) -> String? {
    let der = [UInt8](SecCertificateCopyData(certificate) as Data)
    guard let whole = elements(der, 0..<der.count).first,
        let body = elements(der, whole.contents).first
    else { return nil }
    let fields = elements(der, body.contents)  // version, serial, algorithm, issuer, validity, subject, key
    guard fields.count > 6 else { return nil }
    return SHA256.hash(data: der[fields[6].all]).map { String(format: "%02x", $0) }.joined()
}

/// The DER elements in a range: each with its header, and its contents alone.
private func elements(_ der: [UInt8], _ range: Range<Int>) -> [(all: Range<Int>, contents: Range<Int>)] {
    var found: [(all: Range<Int>, contents: Range<Int>)] = []
    var at = range.lowerBound
    while at + 2 <= range.upperBound {
        let start = at
        var size = Int(der[at + 1])
        at += 2
        if size & 0x80 != 0 {
            let count = size & 0x7f
            guard count <= 4, at + count <= range.upperBound else { return [] }
            size = der[at..<at + count].reduce(0) { $0 << 8 | Int($1) }
            at += count
        }
        guard at + size <= range.upperBound else { return [] }
        found.append((start..<at + size, at..<at + size))
        at += size
    }
    return found
}

private func fingerprint(of trust: SecTrust) -> String? {
    (SecTrustCopyCertificateChain(trust) as? [SecCertificate])?.first.flatMap(fingerprint(of:))
}

/// "NSURLErrorDomain -1200: … < kCFErrorDomainCFNetwork -1200": what the system said, with its causes.
func described(_ error: Error) -> String {
    var parts: [String] = []
    var next: NSError? = error as NSError
    while let error = next, parts.count < 5 {
        var text = "\(error.domain) \(error.code)"
        if parts.isEmpty { text += ": \(error.localizedDescription)" }
        if let stream = error.userInfo["_kCFStreamErrorCodeKey"] { text += " (stream \(stream))" }
        if let path = error.userInfo["_NSURLErrorNWPathKey"] { text += " [path \(path)]" }
        parts.append(text)
        next = error.userInfo[NSUnderlyingErrorKey] as? NSError
    }
    return parts.joined(separator: " < ")
}

/// A URLSession that takes one key, and what it saw on the way.
///
/// One for each fingerprint: a session may take up an earlier TLS session of its own, and then it does
/// not ask about the key again. checkKey() looks for that.
final class PinnedSession: NSObject, URLSessionDataDelegate {
    struct Seen {
        var wasAsked = false
        var found: String?
        var tls = "?"
        var timing = ""
    }

    private let expected: String
    private let lock = NSLock()
    private var seen = Seen()

    private(set) var session: URLSession!

    init(_ fingerprint: String, silence: TimeInterval = 20) {
        expected = fingerprint
        super.init()
        let configuration = URLSessionConfiguration.ephemeral
        configuration.timeoutIntervalForRequest = silence
        configuration.timeoutIntervalForResource = 7 * 24 * 3600
        configuration.tlsMinimumSupportedProtocolVersion = .TLSv12
        configuration.waitsForConnectivity = false
        session = URLSession(configuration: configuration, delegate: self, delegateQueue: nil)
    }

    func takeSeen() -> Seen {
        lock.withLock {
            defer { seen = Seen() }
            return seen
        }
    }

    func urlSession(
        _ session: URLSession, didReceive challenge: URLAuthenticationChallenge,
        completionHandler: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void
    ) {
        guard challenge.protectionSpace.authenticationMethod == NSURLAuthenticationMethodServerTrust,
            let trust = challenge.protectionSpace.serverTrust
        else { return completionHandler(.performDefaultHandling, nil) }
        let found = fingerprint(of: trust)
        lock.withLock {
            seen.wasAsked = true
            seen.found = found
        }
        if found == expected {
            completionHandler(.useCredential, URLCredential(trust: trust))
        } else {
            completionHandler(.cancelAuthenticationChallenge, nil)
        }
    }

    /// `bytes(for:)` asks only here, not at the session's method above: without this the system judges
    /// the certificate by itself, and refuses it.
    func urlSession(
        _ session: URLSession, task: URLSessionTask, didReceive challenge: URLAuthenticationChallenge,
        completionHandler: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void
    ) {
        urlSession(session, didReceive: challenge, completionHandler: completionHandler)
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, didFinishCollecting metrics: URLSessionTaskMetrics) {
        guard let last = metrics.transactionMetrics.last else { return }
        func after(_ date: Date?) -> String {
            guard let date, let start = last.fetchStartDate else { return "-" }
            return String(Int(date.timeIntervalSince(start) * 1000))
        }
        let version: String
        switch last.negotiatedTLSProtocolVersion {
        case .some(.TLSv13): version = "TLS 1.3"
        case .some(.TLSv12): version = "TLS 1.2"
        case .some(let other): version = "TLS \(other.rawValue)"
        case .none: version = "no TLS"
        }
        lock.withLock {
            seen.tls = version
            seen.timing =
                "name \(after(last.domainLookupEndDate)), tcp \(after(last.secureConnectionStartDate)), "
                + "tls \(after(last.secureConnectionEndDate)), first byte \(after(last.responseStartDate)), "
                + "last byte \(after(last.responseEndDate)) ms\(last.isReusedConnection ? ", same connection" : "")"
        }
    }
}

/// The same question over Network.framework, which App Transport Security does not govern. It is the
/// way out if URLSession refuses, so it is tried beside it.
func askWithNetwork(_ setup: Setup, _ host: Setup.Host, port: Int, expected: String) async -> (Bool, String) {
    let queue = DispatchQueue(label: "network")
    let tls = NWProtocolTLS.Options()
    sec_protocol_options_set_min_tls_protocol_version(tls.securityProtocolOptions, .TLSv12)
    // Without this the system may take up an earlier TLS session, and not ask about the key.
    sec_protocol_options_set_tls_resumption_enabled(tls.securityProtocolOptions, false)
    let found = Box("the key was never looked at")
    sec_protocol_options_set_verify_block(
        tls.securityProtocolOptions,
        { _, trust, complete in
            let key = fingerprint(of: sec_trust_copy_ref(trust).takeRetainedValue())
            found.value = key == expected ? "right key" : "wrong key \(key?.prefix(12) ?? "?")…"
            complete(key == expected)
        }, queue)
    guard let nwPort = NWEndpoint.Port(rawValue: UInt16(port)) else { return (false, "no port") }
    let connection = NWConnection(
        host: NWEndpoint.Host(host.name), port: nwPort, using: NWParameters(tls: tls, tcp: .init()))
    let request =
        "GET /healthz HTTP/1.1\r\nHost: \(host.name)\r\nHighraven-Protocol: 1\r\n"
        + "Authorization: Bearer \(setup.token)\r\nConnection: close\r\n\r\n"
    let result: (Bool, String) = await withCheckedContinuation { continuation in
        let isDone = Box(false)
        // Always on the queue, so the first answer wins.
        func finish(_ ok: Bool, _ text: String) {
            guard !isDone.value else { return }
            isDone.value = true
            connection.cancel()
            continuation.resume(returning: (ok, text))
        }
        connection.stateUpdateHandler = { state in
            switch state {
            case .ready:
                connection.send(content: Data(request.utf8), completion: .contentProcessed { _ in })
                connection.receive(minimumIncompleteLength: 1, maximumLength: 4096) { data, _, _, error in
                    if let data, let text = String(data: data, encoding: .utf8) {
                        finish(true, String(text.prefix(while: { $0 != "\r\n" && $0 != "\r" })))
                    } else {
                        finish(false, error.map { "\($0)" } ?? "no answer")
                    }
                }
            case .waiting(let error):
                // It would try again when the network changes. The reason says if the local network
                // is refused.
                let why = connection.currentPath.map { "\($0.unsatisfiedReason)" } ?? "?"
                finish(false, "waiting: \(error) (path: \(why))")
            case .failed(let error):
                finish(false, "\(error)")
            default:
                break
            }
        }
        connection.start(queue: queue)
        queue.asyncAfter(deadline: .now() + 15) { finish(false, "nothing in 15 s") }
    }
    return (result.0, "\(found.value); \(result.1)")
}

/// Only for values that one queue at a time touches.
final class Box<Value>: @unchecked Sendable {
    var value: Value
    init(_ value: Value) { self.value = value }
}
