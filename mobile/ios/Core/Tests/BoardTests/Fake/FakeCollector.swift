import Foundation
import Meaning
import TestSupport

@testable import Board

/// Speaks as a collector does (docs/protocol.md), on this computer alone, and remembers what it was
/// asked.
@MainActor
final class FakeCollector {
    let identity: TestIdentity
    private(set) var server: LocalServer!

    /// As "GET /sessions".
    var asked: [String] = []
    /// Of pairing, as "start" and "reveal".
    var steps: [String] = []
    var following: [Bool] = []
    var queries: [String: [[String: String]]] = [:]
    /// What was asked to change, as "archived {"archived":true}".
    var changes: [String] = []
    var lastEventIds: [String?] = []
    /// What was said to be handled.
    var handled: [String] = []
    var removals = 0
    /// The number that it shows.
    var number = ""
    let viewerToken = "hrv_" + String(repeating: "v", count: 43)

    // What the test wants it to be.
    var name = "Home"
    var health = #"{"app": "highraven-collector", "name": "Home", "protocol": 1}"#
    var isOpen = true
    var isAllowed = false
    /// Of a step of pairing. Nil for the usual answer.
    var pairs: (_ step: String) -> Reply? = { _ in nil }
    /// Of everything that needs a token.
    var refuses: Reply?
    var sessions = #"{"sessions": []}"#
    var beforeSessions: () async -> Void = {}
    var activity = #"{"entries": [], "more": ""}"#
    var hours: Reply = .text(200, #"{"day": "2026-12-18", "today": "2026-12-18", "hours": []}"#)
    /// Of the next words that somebody follows, one for each. Without one it takes them.
    var followingAnswers: [Reply] = []
    /// Of a change.
    var changed: Reply = .text(204, "")
    var notices = #"{"notices": [], "newest": 0}"#
    var looks =
        #"{"looks": [{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "icon"}]}"#

    /// The levels and the switches.
    var attention: Reply = .text(200, FakeCollector.levels)
    /// To a GET of the address of a title, which a collector that can rename a session knows for PUT alone.
    var title: Reply = refusal(405, "method_not_allowed")
    /// Of names that no app knows.
    static let levels = """
        {"levels": [{"id": "usual", "name": "Usual", "default": true},
                    {"id": "asleep", "name": "Asleep", "about": "Tells of nothing.", "icon": "lucide:moon"}],
         "switches": [{"id": "starred", "name": "Starred"}]}
        """

    /// The streams that were opened, in order. A test takes them.
    private var streams: [FakeStream] = []
    private var everyStream: [FakeStream] = []
    private var start: JSONObject = [:]
    private let random = Data(repeating: 7, count: 32)

    init(_ identity: TestIdentity = .home, port: Int = 0) async throws {
        self.identity = identity
        server = try await LocalServer(identity, port: port) { [weak self] asked in
            await self?.answer(asked) ?? .broken
        }
    }

    var address: Address { server.address }
    var fingerprint: Fingerprint { identity.fingerprint }

    func close() async {
        for stream in everyStream { stream.end() }
        await server.close()
    }

    func nextStream() async throws -> FakeStream {
        try await waitUntil("a stream is opened") { !self.streams.isEmpty }
        return streams.removeFirst()
    }

    private func answer(_ request: Asked) async -> Reply {
        // Nothing secret may be in an address.
        precondition(!"\(request.path) \(request.query)".contains(/hr[a-z]_/))
        asked.append("\(request.method) \(request.path)")
        let body = jsonObject(of: request.body) ?? [:]
        switch request.path {
        case "/healthz": return .text(200, health)
        case "/pair":
            steps.append(body.text("step"))
            return pairs(body.text("step")) ?? pair(body)
        case "/machines/this":
            removals += 1
            return .text(204, "")
        default: break
        }
        if let refuses { return refuses }
        guard request.headers["authorization"] == "Bearer \(viewerToken)" else { return refusal(401, "unauthorized") }
        queries[request.path, default: []].append(request.query)
        switch (request.method, request.path) {
        case (_, "/stream"):
            lastEventIds.append(request.headers["last-event-id"])
            let stream = FakeStream()
            streams.append(stream)
            everyStream.append(stream)
            return .stream(stream)
        case ("PUT", "/following"):
            following.append(body.flag("following"))
            return followingAnswers.isEmpty ? .text(204, "") : followingAnswers.removeFirst()
        case ("POST", "/notices/handled"):
            handled.append(body.jsonText)
            return .text(204, "")
        case (_, "/sessions"):
            let now = sessions
            await beforeSessions()
            return .text(200, now)
        case ("PUT", "/sessions/claude:1/archived"), ("PUT", "/sessions/claude:1/category"),
            ("PUT", "/sessions/claude:1/aside"), ("PUT", "/sessions/claude:1/attention"),
            ("PUT", "/sessions/claude:1/switches"), ("PUT", "/sessions/claude:1/title"), ("PUT", "/looks"):
            changes.append("\(request.path.split(separator: "/").last ?? "") \(body.jsonText)")
            return changed
        case ("GET", "/sessions/any/title"): return title
        case (_, "/sessions/claude:1"):
            return .text(200, #"{"id": "claude:1", "title": "One, asked for", "state": "working"}"#)
        case (_, "/sessions/claude:1/history"):
            return .text(200, #"{"entries": [{"cursor": "7", "kind": "start"}], "more": "7"}"#)
        case (_, "/activity"): return .text(200, activity)
        case (_, "/hours"): return hours
        case (_, "/categories"):
            return .text(
                200, ##"{"categories": [{"id": 3, "name": "Client work", "colour": "#aa0000"}], "projects": {}}"##)
        case (_, "/accounts"):
            return .text(200, #"{"accounts": [{"id": "a1", "agent": "claude", "name": "work", "places": []}]}"#)
        case (_, "/attention"): return attention
        case (_, "/looks"): return .text(200, looks)
        case (_, "/notices"): return .text(200, notices)
        case (_, "/usage"):
            return .text(
                200,
                #"{"usage": [{"agent": "claude", "account_id": "a1", "taken_at": "2026-12-01T11:58:00Z", "limits": [{"minutes": 300, "used": 12}]}]}"#
            )
        case (_, "/forges"):
            return .text(200, #"{"troubles": [{"host": "github.com", "kind": "github", "trouble": "rejected"}]}"#)
        default: return refusal(404, "not_found")
        }
    }

    private func pair(_ message: JSONObject) -> Reply {
        switch message.text("step") {
        case "start":
            guard isOpen else { return refusal(403, "pairing_closed") }
            start = message
            return .text(200, #"{"id": "p1", "name": "\#(name)", "random": "\#(toHex(random))"}"#)
        case "reveal":
            guard let own = fromHex(message.text("random")), let machineKey = fromHex(start.text("machine_key")),
                toHex(
                    pairingCommitment(
                        machineName: start.text("name"), machineKey: machineKey, machineRandom: own))
                    == start.text("commitment")
            else { return over("failed") }
            number = pairingNumber(
                collector: fingerprint, collectorName: name, machineName: start.text("name"),
                machineKey: machineKey, machineRandom: own, collectorRandom: random)
            return .text(200, #"{"state": "waiting"}"#)
        case "status": return .text(200, isAllowed ? #"{"state": "allowed"}"# : #"{"state": "waiting"}"#)
        case "collect":
            guard isAllowed else { return refusal(409, "pairing_waiting") }
            guard let proof = fromHex(message.text("proof")),
                toHex(machineKey(proof: proof)) == start.text("machine_key")
            else { return over("failed") }
            guard start.text("kind") == "viewer" else { return refusal(400, "bad_request") }
            return .text(200, #"{"viewer_token": "\#(viewerToken)"}"#)
        default: return .text(200, "{}")
        }
    }
}

func refusal(_ status: Int, _ code: String, _ more: String = "") -> Reply {
    .text(status, #"{"error": "\#(code)", "message": "no"\#(more)}"#)
}

func over(_ reason: String) -> Reply { refusal(410, "pairing_over", #", "reason": "\#(reason)""#) }

/// Tokens in memory, as a test may not touch the Keychain of whoever runs it.
@MainActor
final class MemoryTokens: TokenKeeper {
    var tokens: [Fingerprint: Token] = [:]
    /// As while the device is locked.
    var isLocked = false
    var isFull = false

    func token(of collector: Fingerprint) -> Token? { isLocked ? nil : tokens[collector] }

    func keep(_ token: Token, of collector: Fingerprint) throws {
        if isFull { throw CocoaError(.fileWriteOutOfSpace) }
        tokens[collector] = token
    }

    func remove(of collector: Fingerprint) { tokens[collector] = nil }

    func removeAll(but collectors: Set<Fingerprint>) {
        tokens = tokens.filter { collectors.contains($0.key) }
    }
}

struct NeverCame: Error, CustomStringConvertible {
    let description: String
}

/// Looks again and again. The limit is long enough for a busy computer: a test that passes never
/// waits for it.
@MainActor
func waitUntil(_ what: @autoclosure () -> String, _ isIt: () -> Bool) async throws {
    let end = ContinuousClock.now + .seconds(30)
    while !isIt() {
        guard ContinuousClock.now < end else { throw NeverCame(description: "it never came to this: \(what())") }
        try await Task.sleep(for: .milliseconds(5))
    }
}

/// The only place for a fixed time, to see that nothing happens.
@MainActor
func staysFalse(for time: Duration = .milliseconds(300), _ isIt: () -> Bool) async -> Bool {
    let end = ContinuousClock.now + time
    while ContinuousClock.now < end {
        if isIt() { return false }
        try? await Task.sleep(for: .milliseconds(5))
    }
    return !isIt()
}

let firstViews = [ViewList.nowView("Now"), ViewList.byProjectView("By project")]

/// A folder of its own for one test, which goes with this.
final class TestFolder {
    let url = URL.temporaryDirectory.appending(path: "highraven-\(UUID().uuidString)", directoryHint: .isDirectory)

    deinit { try? FileManager.default.removeItem(at: url) }
}

func fingerprint(_ digit: String) -> Fingerprint {
    guard let found = Fingerprint(text: String(repeating: digit, count: 64)) else { preconditionFailure(digit) }
    return found
}

func newlyPaired(_ digit: String, _ name: String) -> NewlyPaired {
    NewlyPaired(
        fingerprint: fingerprint(digit), name: name, addresses: [Address(host: "192.0.2.\(digit)", port: usualPort)],
        token: Token("hrv_" + String(repeating: digit, count: 43)))
}
