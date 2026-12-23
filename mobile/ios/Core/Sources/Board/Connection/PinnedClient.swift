import Foundation
import Meaning

/// How a request ended.
public enum Answer: Hashable, Sendable {
    /// An answer without a body is an empty object.
    case ok(JSONObject)
    case refused(status: Int, Refusal)
    /// Another key than the expected one, so nothing was sent.
    case wrongKey
    /// The system does not let this app reach the local network, or still asks whether it may.
    case notAllowed
    /// No connection, no TLS, or it broke before the end of the answer.
    case unreachable
    /// Not JSON, or far too much.
    case nonsense

    /// Nil for every other answer.
    var json: JSONObject? {
        if case .ok(let json) = self { json } else { nil }
    }

    var status: Int? {
        if case .refused(let status, _) = self { status } else { nil }
    }
}

/// What comes on a stream.
enum StreamPart: Hashable, Sendable {
    /// Something arrived, if only a comment: the connection is alive.
    case heard
    case event(ServerEvent)
    /// The last one. Nil when the collector ended a stream that it had opened.
    case ended(Answer?)
}

/// Where a collector answered, with what its `/healthz` said if it was asked, or why it did nowhere.
enum Reached: Hashable, Sendable {
    case at(Address, health: Answer?)
    case nowhere(Answer)
}

/// Speaks HTTPS to one collector, which is known by its key and by nothing else. The address may
/// change: whoever answers there must have that key. No proxy, cookie, cache or redirect is used.
///
/// Each has a `URLSession` of its own, and so TLS sessions of its own: a resumed one is not checked
/// again, so it must never come from a client that takes another key.
final class PinnedClient: Sendable {
    private static let protocolVersion = "1"
    static let largestRefusal = 16 * 1024

    let check: KeyCheck
    let session: URLSession

    /// Only a server with this key. Without one, for pairing with an address that says nothing of its
    /// key: it takes the first key that it meets, keeps to it from then on, and sends no token.
    init(key: Fingerprint?) {
        check = KeyCheck(expected: key)
        let configuration = URLSessionConfiguration.ephemeral
        configuration.tlsMinimumSupportedProtocolVersion = .TLSv12  // and 1.3
        configuration.waitsForConnectivity = false
        configuration.connectionProxyDictionary = [:]
        configuration.httpShouldSetCookies = false
        configuration.httpCookieAcceptPolicy = .never
        configuration.httpCookieStorage = nil
        configuration.urlCache = nil
        configuration.urlCredentialStorage = nil
        configuration.httpMaximumConnectionsPerHost = 16  // the stream takes one for itself
        session = URLSession(configuration: configuration, delegate: check, delegateQueue: nil)
    }

    deinit {
        // Also what lets go of the delegate.
        session.invalidateAndCancel()
    }

    /// The expected key, or the one that was met first.
    var key: Fingerprint? { check.key }

    /// Ends every request that is under way.
    func close() {
        session.getAllTasks { tasks in
            for task in tasks { task.cancel() }
        }
    }

    /// The whole answer to one request, which is sent once: the system does not repeat one whose
    /// connection broke (docs/platforms.md, "iOS").
    func send(
        _ method: String, _ address: Address, _ path: [String], query: [String: String] = [:],
        body: JSONObject? = nil, token: Token? = nil, limit: Duration = .seconds(20),
        most: Int = 64 * 1024 * 1024
    ) async -> Answer {
        guard var request = request(address, path, query, token, silence: limit) else { return .wrongKey }
        request.httpMethod = method
        if body != nil || (method != "GET" && method != "DELETE") {
            request.httpBody = Data((body ?? [:]).jsonText.utf8)
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        }
        let ready = request
        let answer = await withTimeLimit(limit) { [self] in
            do {
                let (bytes, response) = try await session.bytes(for: ready)
                return try await answer(response, bytes, most)
            } catch {
                return failure(error, address)
            }
        }
        return answer ?? .unreachable
    }

    /// Follows a stream until it ends, or until nobody wants it any more.
    func follow(
        _ address: Address, _ path: [String], token: Token, lastId: String = "", silence: Duration = .seconds(40),
        query: [String: String] = [:]
    ) -> AsyncStream<StreamPart> {
        var request = request(address, path, query, token, silence: silence)
        request?.setValue("text/event-stream", forHTTPHeaderField: "Accept")
        if !lastId.isEmpty { request?.setValue(lastId, forHTTPHeaderField: "Last-Event-ID") }
        let ready = request
        return AsyncStream { parts in
            let reading = Task.detached { [self] in
                guard let ready else {
                    parts.yield(.ended(.wrongKey))
                    return parts.finish()
                }
                do {
                    let (bytes, response) = try await session.bytes(for: ready)
                    if (response as? HTTPURLResponse)?.statusCode == 200 {
                        try await readEvents(bytes) { parts.yield($0) }
                        parts.yield(.ended(nil))
                    } else {
                        parts.yield(.ended(try await answer(response, bytes, Self.largestRefusal)))
                    }
                } catch {
                    parts.yield(.ended(failure(error, address)))
                }
                parts.finish()
            }
            parts.onTermination = { _ in reading.cancel() }
        }
    }

    /// The first of these addresses where the collector answers. The others are asked a little later
    /// each, or as soon as the one before has failed, so that one that is gone costs little.
    func reach(_ addresses: [Address], apart: Duration = .milliseconds(300)) async -> Reached {
        await withTaskGroup(of: Asked.self) { group in
            var waiting = addresses[...]
            var asking = 0
            var failures: [Answer] = []
            func askNext() {
                guard let address = waiting.popFirst() else { return }
                asking += 1
                group.addTask { [self] in
                    .answered(address, await send("GET", address, ["healthz"], most: Self.largestRefusal))
                }
                let number = waiting.count
                if number > 0 {
                    group.addTask {
                        try? await Task.sleep(for: apart)
                        return .itsTime(number)
                    }
                }
            }
            askNext()
            defer { group.cancelAll() }
            while asking > 0, let asked = await group.next() {
                switch asked {
                case .itsTime(let number): if number == waiting.count { askNext() }
                case .answered(let address, let answer):
                    switch answer {
                    case .ok, .refused: return .at(address, health: answer)
                    default:
                        asking -= 1
                        failures.append(answer)
                        askNext()
                    }
                }
            }
            // The most telling one.
            return .nowhere([.wrongKey, .nonsense, .notAllowed].first(where: failures.contains) ?? .unreachable)
        }
    }

    private enum Asked: Sendable {
        case answered(Address, Answer)
        /// For the next address, when there are still as many as that.
        case itsTime(Int)
    }

    /// Nil when there may be no such request: one that takes the first key it meets does not know yet
    /// whom it speaks to, so it gets no token.
    func request(
        _ address: Address, _ path: [String], _ query: [String: String], _ token: Token?, silence: Duration
    ) -> URLRequest? {
        guard token == nil || !check.takesFirst, let url = address.url(path: path, query: query) else { return nil }
        // On the request, whose limit wins over that of the session.
        var request = URLRequest(
            url: url, cachePolicy: .reloadIgnoringLocalAndRemoteCacheData, timeoutInterval: silence / .seconds(1))
        request.setValue(Self.protocolVersion, forHTTPHeaderField: "Highraven-Protocol")
        if let token { request.setValue("Bearer \(token.text)", forHTTPHeaderField: "Authorization") }
        return request
    }

    private func failure(_ error: any Error, _ address: Address) -> Answer {
        if check.hasRefused(address), (error as? URLError)?.code == .cancelled, !Task.isCancelled { return .wrongKey }
        return isForbidden(error) ? .notAllowed : .unreachable
    }
}

/// Whether the system kept this app from the local network. It says so only for an address, and only
/// here: by name, the request ends like one to a computer that is off.
private func isForbidden(_ error: any Error) -> Bool {
    var next: NSError? = error as NSError
    while let error = next {
        if let path = error.userInfo["_NSURLErrorNWPathKey"], "\(path)".contains("Local network prohibited") {
            return true
        }
        next = error.userInfo[NSUnderlyingErrorKey] as? NSError
    }
    return false
}

private func readEvents(_ bytes: URLSession.AsyncBytes, _ give: (StreamPart) -> Void) async throws {
    var reader = EventReader()
    for try await byte in bytes {
        let event = try reader.read(byte)
        // Each line, so also a comment, and not each byte.
        if byte == UInt8(ascii: "\n") { give(.heard) }
        if let event { give(.event(event)) }
    }
}

private func answer(_ response: URLResponse, _ bytes: URLSession.AsyncBytes, _ most: Int) async throws -> Answer {
    var body: [UInt8] = []
    if response.expectedContentLength > most {
        bytes.task.cancel()
        return .nonsense
    }
    body.reserveCapacity(max(0, Int(response.expectedContentLength)))
    for try await byte in bytes {
        body.append(byte)
        if body.count > most {
            bytes.task.cancel()
            return .nonsense
        }
    }
    let status = (response as? HTTPURLResponse)?.statusCode ?? 0
    let json = jsonObject(of: Data(body))
    guard (200..<300).contains(status) else { return .refused(status: status, Refusal(json: json ?? [:])) }
    return body.isEmpty ? .ok([:]) : json.map(Answer.ok) ?? .nonsense
}

/// Nil when it takes longer than that.
func withTimeLimit<Value: Sendable>(
    _ limit: Duration, _ work: @escaping @Sendable () async -> Value
) async -> Value? {
    await withTaskGroup(of: Value?.self) { group in
        group.addTask { await work() }
        group.addTask {
            try? await Task.sleep(for: limit)
            return nil
        }
        defer { group.cancelAll() }
        return await group.next() ?? nil
    }
}
