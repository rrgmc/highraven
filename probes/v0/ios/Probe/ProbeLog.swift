import Foundation
import os

/// One file, which outlives the app, and what the screen shows of it. Never a token.
final class ProbeLog: ObservableObject, @unchecked Sendable {
    static let shared = ProbeLog()

    let file = URL.documentsDirectory.appending(path: "v0-log.txt")
    /// The newest last. Only the main queue touches it.
    @Published private(set) var lines: [String] = []

    private let queue = DispatchQueue(label: "log")
    private let time = DateFormatter()
    private let system = Logger(subsystem: Bundle.main.bundleIdentifier ?? "v0", category: "V0")

    private init() {
        time.locale = Locale(identifier: "en_US_POSIX")
        time.dateFormat = "dd HH:mm:ss.SSS"
        if let old = try? String(contentsOf: file, encoding: .utf8) {
            lines = old.split(separator: "\n").suffix(300).map(String.init)
        }
    }

    func add(_ text: String) {
        queue.async { [self] in
            let line = "\(time.string(from: Date()))  \(text)"
            system.info("\(text, privacy: .public)")
            if let handle = try? FileHandle(forWritingTo: file) {
                _ = try? handle.seekToEnd()
                try? handle.write(contentsOf: Data((line + "\n").utf8))
                try? handle.close()
            } else {
                try? Data((line + "\n").utf8).write(to: file)
            }
            DispatchQueue.main.async {
                self.lines.append(line)
                if self.lines.count > 600 { self.lines.removeFirst(300) }
            }
        }
    }

    func clear() {
        queue.async { [self] in
            try? FileManager.default.removeItem(at: file)
            DispatchQueue.main.async { self.lines = [] }
        }
    }
}

func log(_ text: String) { ProbeLog.shared.add(text) }
