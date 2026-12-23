import Dispatch
import Network

/// The network that this device uses.
public enum NetworkPath {
    /// Each time that the device goes over to another network, or has one again. One change of the
    /// network can come as several within seconds (docs/platforms.md, "iOS").
    public static func changes() -> AsyncStream<Void> {
        AsyncStream { continuation in
            let monitor = NWPathMonitor()
            let news = PathNews.Box()
            monitor.pathUpdateHandler = { path in
                if news.isNews(PathNews.Look(path)) { continuation.yield() }
            }
            continuation.onTermination = { _ in monitor.cancel() }
            monitor.start(queue: DispatchQueue(label: "highraven.network"))
        }
    }
}

/// Which of the system's words about the network say that there is another one.
struct PathNews {
    struct Look: Equatable {
        var isUsable: Bool
        /// Its interfaces, the preferred first, and its routers: another Wi-Fi has the same interface.
        var way: [String]

        init(isUsable: Bool, way: [String]) {
            self.isUsable = isUsable
            self.way = way
        }

        init(_ path: NWPath) {
            self.init(
                isUsable: path.status == .satisfied,
                way: path.availableInterfaces.map(\.name) + path.gateways.map { "\($0)" })
        }
    }

    private var last: Look?

    /// The first one names the network that there is already.
    mutating func isNews(_ next: Look) -> Bool {
        defer { last = next }
        return last != nil && next != last && next.isUsable
    }

    /// Only for the queue of one monitor.
    final class Box: @unchecked Sendable {
        private var news = PathNews()
        func isNews(_ next: Look) -> Bool { news.isNews(next) }
    }
}
