import Foundation
import Network
import SwiftUI
import UIKit

struct Row: Identifiable {
    let id: Int
    let text: String
}

@MainActor
final class Model: ObservableObject {
    @Published var setup: Setup?
    @Published var chosen = 0 { didSet { UserDefaults.standard.set(chosen, forKey: "host") } }
    @Published var rows: [Row] = []
    @Published var isStreaming = false
    @AppStorage("atStart") var atStart = false
    @AppStorage("keep") var keepsInBackground = true

    private var stream: Stream?
    private var leftAt: Int?
    private var streamWasOpen = false
    private let monitor = NWPathMonitor()
    private var lastPath = ""
    /// Of a measured opening: where it began, and from what. Until its list is shown.
    private var opening: (begin: Int, from: String)?

    init() {
        let info = Bundle.main.infoDictionary
        let ats = (info?["NSAppTransportSecurity"] as? [String: Any])?.keys.joined(separator: ", ") ?? "nothing"
        log(
            "--- started \(Bundle.main.bundleIdentifier ?? "?") on \(UIDevice.current.systemName) "
                + "\(UIDevice.current.systemVersion), \(UIDevice.current.model), App Transport Security: \(ats)")
        if let line = UserDefaults.standard.string(forKey: "setup") { setup = Setup(line) }
        chosen = min(UserDefaults.standard.integer(forKey: "host"), (setup?.hosts.count ?? 1) - 1)
        watchNetwork()
        if atStart, setup != nil { openAndMeasure(processStart(), "process start") }
    }

    private var host: Setup.Host? { setup.map { $0.hosts[min(max(chosen, 0), $0.hosts.count - 1)] } }

    func save(_ line: String) {
        guard let read = Setup(line) else { return log("setup: this is not a setup line") }
        stopStream()
        setup = read
        chosen = min(chosen, read.hosts.count - 1)
        UserDefaults.standard.set(line, forKey: "setup")
        log("setup: saved, with \(read.hosts.map(\.label).joined(separator: ", "))")
    }

    // MARK: 1: the key

    func checkKey(all: Bool) {
        guard let setup, let host else { return log("setup: paste the setup line first") }
        Task {
            for host in all ? setup.hosts : [host] {
                log("key check: \(host.label)")
                let collector = PinnedSession(setup.fingerprint)
                let impostor = PinnedSession(setup.impostorFingerprint)
                let new = setup.impostorPort
                let old = new + 1
                await ask(collector, setup, host, setup.port, "  collector", wanted: true)
                await ask(collector, setup, host, new, "  impostor, TLS 1.3", wanted: false)
                await ask(collector, setup, host, old, "  impostor, TLS 1.2", wanted: false)
                // The live stream's way, which asks about the key in another place.
                await ask(collector, setup, host, new, "  impostor, as a stream", wanted: false, asStream: true)
                // The impostor with its own fingerprint: it must log these two requests, or its
                // silence about the others proves nothing.
                await ask(impostor, setup, host, new, "  control, TLS 1.3", wanted: true)
                await ask(impostor, setup, host, old, "  control, TLS 1.2", wanted: true)
                // TLS may take up an earlier session, and then nobody looks at the key.
                await ask(collector, setup, host, new, "  impostor, TLS 1.3, again", wanted: false)
                await ask(collector, setup, host, old, "  impostor, TLS 1.2, again", wanted: false)
                collector.session.invalidateAndCancel()
                impostor.session.invalidateAndCancel()
                // The way without URLSession.
                for (name, port, isRight) in [("collector", setup.port, true), ("impostor", new, false)] {
                    let (ok, text) = await askWithNetwork(setup, host, port: port, expected: setup.fingerprint)
                    let isWanted = isRight ? ok : !ok && text.contains("wrong key")
                    log("  Network.framework, \(name): \(isWanted ? "ok" : "NOT AS WANTED"): \(text)")
                }
            }
            log("key check: done")
        }
    }

    private func ask(
        _ client: PinnedSession, _ setup: Setup, _ host: Setup.Host, _ port: Int, _ what: String, wanted: Bool,
        asStream: Bool = false
    ) async {
        guard let request = setup.request(host, port: port, "/healthz") else {
            return log("\(what): not an address")
        }
        _ = client.takeSeen()
        var isAnswered = false
        var result: String
        do {
            var data = Data()
            let answer: URLResponse
            if asStream {
                let (bytes, response) = try await client.session.bytes(for: request)
                for try await byte in bytes { data.append(byte) }
                answer = response
            } else {
                (data, answer) = try await client.session.data(for: request)
            }
            isAnswered = true
            result = "status \((answer as? HTTPURLResponse)?.statusCode ?? 0), "
                + String(decoding: data.prefix(60), as: UTF8.self)
        } catch {
            result = described(error)
        }
        // The metrics come on the session's own queue, a moment later.
        try? await Task.sleep(for: .milliseconds(100))
        let seen = client.takeSeen()
        // "key not asked for" before a failure is App Transport Security, or no connection at all.
        let key = seen.wasAsked ? "key \(seen.found?.prefix(12) ?? "unreadable")…" : "KEY NOT ASKED FOR"
        // A refusal counts only when it was ours: one by the system, or a collector that is off,
        // looks the same from outside.
        let isRight = wanted ? isAnswered : !isAnswered && seen.wasAsked
        log("\(what): \(isRight ? "ok" : "NOT AS WANTED"): \(key), \(result) (\(seen.tls), \(seen.timing))")
    }

    // MARK: 2: the local network

    func openSettings() {
        if let url = URL(string: UIApplication.openSettingsURLString) { UIApplication.shared.open(url) }
    }

    // MARK: 3: the live stream

    func startStream() {
        guard stream == nil else { return }
        guard let setup, let host else { return log("setup: paste the setup line first") }
        UIApplication.shared.isIdleTimerDisabled = true
        isStreaming = true
        let client = PinnedSession(setup.fingerprint)
        stream = Stream(setup, host) { [weak self] in
            guard let self else { return }
            if let opening = self.opening { log("opening: reset after \(now() - opening.begin) ms") }
            Task { await self.loadSessions(client, setup, host) }
        }
    }

    func stopStream() {
        stream?.close()
        stream = nil
        isStreaming = false
        UIApplication.shared.isIdleTimerDisabled = false
    }

    func phaseChanged(_ phase: ScenePhase) {
        switch phase {
        case .background:
            leftAt = now()
            streamWasOpen = stream != nil
            log("screen: left")
            if !keepsInBackground { stopStream() }
        case .active:
            guard let left = leftAt else { return }
            leftAt = nil
            let heard = stream?.secondsSinceHeard.map { ", stream last heard \($0) s ago" } ?? ""
            log("screen: back after \((now() - left) / 1000) s\(heard)")
            if stream == nil, streamWasOpen {
                startStream()
            } else if let silence = stream?.secondsSinceHeard, silence > 30 {
                stream?.connectAgain("it was silent too long")
            }
        default:
            log("screen: \(phase)")
        }
    }

    private func watchNetwork() {
        monitor.pathUpdateHandler = { [weak self] path in
            let kinds = path.availableInterfaces.map { "\($0.name) \($0.type)" }.joined(separator: " + ")
            let text = "\(path.status), \(kinds)"
            Task { @MainActor in
                guard let self, text != self.lastPath else { return }
                let isFirst = self.lastPath.isEmpty
                self.lastPath = text
                log("network: now \(text)")
                if !isFirst, path.status == .satisfied { self.stream?.connectAgain("the network changed") }
            }
        }
        monitor.start(queue: .main)
    }

    // MARK: 5: the time from opening

    /// As the design has it: the stream first, and its reset loads the sessions.
    func openAndMeasure(_ begin: Int, _ from: String) {
        log("opening: measured from \(from), screen made after \(now() - begin) ms")
        stopStream()
        opening = (begin, from)
        startStream()
    }

    private func loadSessions(_ client: PinnedSession, _ setup: Setup, _ host: Setup.Host) async {
        guard let request = setup.request(host, "/sessions") else { return }
        _ = client.takeSeen()
        do {
            let (data, answer) = try await client.session.data(for: request)
            let http = answer as? HTTPURLResponse
            guard http?.statusCode == 200 else { return log("sessions: status \(http?.statusCode ?? 0)") }
            let parsing = now()
            let list = (try JSONSerialization.jsonObject(with: data) as? [String: Any])?["sessions"] as? [[String: Any]]
            rows = (list ?? []).enumerated().map { number, session in
                let parts = ["state", "title", "summary"].map { session[$0] as? String ?? "" }
                return Row(id: number, text: "\(parts[0])  \(parts[1])\n\(parts[2])")
            }
            let parsed = now() - parsing
            let count = rows.count
            let opening = opening
            self.opening = nil
            let shown = { (at: Int) in
                let seen = client.takeSeen()
                log(
                    "sessions: \(count) in \(data.count) bytes, encoding "
                        + "\(http?.value(forHTTPHeaderField: "Content-Encoding") ?? "none"), "
                        + "read in \(parsed) ms, request: \(seen.timing)")
                if let opening { log("opening: LIST SHOWN \(at - opening.begin) ms after \(opening.from)") }
            }
            // After the pass of the main queue that draws the new rows.
            CATransaction.begin()
            CATransaction.setCompletionBlock { DispatchQueue.main.async { shown(now()) } }
            CATransaction.commit()
        } catch {
            log("sessions: \(described(error))")
        }
    }

    // MARK: 6: a session's own app

    /// Opens the address of a session with Remote Control on. The ID is the user's own: never logged.
    func openInClaude(_ text: String) {
        let id = text.trimmingCharacters(in: .whitespacesAndNewlines).split(separator: "/").last.map(String.init) ?? ""
        guard !id.isEmpty, id.allSatisfy({ $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_" || $0 == "-") }),
            let url = URL(string: "https://claude.ai/code/\(id)")
        else { return log("claude: type the session's ID, or paste its address") }
        Task {
            // Only an app that takes the address for itself. Without one the browser gets it, as with
            // a plain open.
            if await UIApplication.shared.open(url, options: [.universalLinksOnly: true]) {
                return log("claude: OPENED IN AN APP")
            }
            let isOpen = await UIApplication.shared.open(url)
            log("claude: no app takes the address, \(isOpen ? "OPENED IN THE BROWSER" : "NOT OPENED")")
        }
    }

    // MARK: links

    func take(_ link: URL) {
        let text = link.absoluteString
        if text.contains(":setup?") {
            log("link: a setup line")
            return save(text)
        }
        log("link: OPENED WITH \(text)")
        guard text.hasPrefix("highraven:session/"), let setup, let host,
            let id = String(text.dropFirst(18)).removingPercentEncoding?
                .addingPercentEncoding(withAllowedCharacters: .alphanumerics),
            let request = setup.request(host, "/sessions/\(id)")
        else { return }
        Task {
            do {
                let client = PinnedSession(setup.fingerprint)
                let (data, answer) = try await client.session.data(for: request)
                let title = (try? JSONSerialization.jsonObject(with: data) as? [String: Any])?["title"]
                log("link: status \((answer as? HTTPURLResponse)?.statusCode ?? 0), the session is \"\(title ?? "?")\"")
            } catch {
                log("link: \(described(error))")
            }
        }
    }
}

/// When the system started this process, on the clock of now().
private func processStart() -> Int {
    var info = kinfo_proc()
    var size = MemoryLayout<kinfo_proc>.stride
    var name = [CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()]
    guard sysctl(&name, u_int(name.count), &info, &size, nil, 0) == 0 else { return now() }
    let start = info.kp_proc.p_un.__p_starttime
    let wall = Double(start.tv_sec) + Double(start.tv_usec) / 1_000_000
    return now() - Int((Date().timeIntervalSince1970 - wall) * 1000)
}
