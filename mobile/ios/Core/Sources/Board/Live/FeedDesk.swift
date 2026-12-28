import Meaning
import Observation

/// A list of what happened, as it stands.
public struct LoadedFeed: Hashable, Sendable {
    public enum Part: Hashable, Sendable { case newest, older }

    /// Nil until its first page is there.
    public var feed: Feed?
    /// The request that got no answer while the collector was there.
    public var failed: Part?
    public var isLoadingOlder = false

    public init(feed: Feed? = nil, failed: Part? = nil) {
        self.feed = feed
        self.failed = failed
    }
}

/// What happened in all sessions of one collector, for one filter, in memory alone. It asks for nothing
/// unless somebody follows it.
@MainActor
@Observable
public final class FeedDesk {
    static let page = 100
    /// What the collector gives at most.
    static let largestPage = 1000

    public let collector: Fingerprint
    public let query: FeedQuery
    public private(set) var loaded = LoadedFeed()

    @ObservationIgnored private let board: any SessionBoard
    /// Between two requests for the newest: a busy board changes all the time.
    @ObservationIgnored private let rest: Duration
    @ObservationIgnored private let news = Signal()
    @ObservationIgnored private let work = SharedWork()
    @ObservationIgnored private var older: Task<Void, Never>?
    @ObservationIgnored private var readers: [Int: () -> Bool] = [:]
    @ObservationIgnored private var count = 0

    init(_ board: any SessionBoard, _ collector: Fingerprint, _ query: FeedQuery, rest: Duration = .seconds(2)) {
        self.board = board
        self.collector = collector
        self.query = query
        self.rest = rest
    }

    var isFollowed: Bool { work.isFollowed }

    /// Whoever is there needs nothing older, and it is asked for again when it is wanted.
    private var isAtTop: Bool { readers.values.allSatisfy { $0() } }

    private var isLive: Bool { Reach(board.state, collector).isLive }

    /// Keeps it up to date until the task is canceled, so for as long as it can be seen. `isAtTop` says
    /// whether the newest entry shows.
    public func follow(isAtTop: @escaping () -> Bool) async {
        count += 1
        let number = count
        readers[number] = isAtTop
        await work.follow(start)
        readers[number] = nil
        if !isFollowed { stopOlder() }
    }

    private func start() -> [Task<Void, Never>] {
        news.clear()
        return [
            Task { [weak self, board, collector, news] in
                await watch({ Reach(board.state, collector) }) {
                    if $0.isLive { news.set() }
                    if $0.isRemoved { self?.loaded = LoadedFeed() }
                }
            },
            Task { [board, news] in
                for await _ in board.activity() { news.set() }
            },
            Task { [weak self, news, rest] in
                while !Task.isCancelled {
                    await news.wait()
                    if Task.isCancelled { return }
                    // Many pages at once cost more, so they come less often, unless one is back at the top.
                    var rests = await self?.refresh() ?? 1
                    repeat {
                        try? await Task.sleep(for: rest)
                        rests -= 1
                    } while rests > 0 && self?.isAtTop == false
                }
            },
        ]
    }

    private func stopOlder() {
        older?.cancel()
        older = nil
        if loaded.isLoadingOlder { loaded.isLoadingOlder = false }
    }

    /// The next page. Nothing when there is none, and after a failure only by `tryAgain`.
    public func loadOlder() {
        guard isLive, loaded.failed == nil, !loaded.isLoadingOlder, let feed = loaded.feed,
            !feed.more.isEmpty, !feed.isFull
        else { return }
        loaded.isLoadingOlder = true
        older = Task { [weak self, board, collector, query] in
            let page = await board.feed(of: collector, query, before: feed.more, limit: Self.page)
            if Task.isCancelled { return }
            self?.take(page, before: feed.more)
        }
    }

    private func take(_ page: ActivityPage?, before: String) {
        var next = loaded
        next.isLoadingOlder = false
        // The list can have begun anew meanwhile, and this page would not fit.
        if let feed = next.feed, feed.more == before {
            if let page { next.feed = feed.withOlder(page) } else if isLive { next.failed = .older }
        }
        loaded = next
    }

    /// After a request that got no answer.
    public func tryAgain() {
        let failed = loaded.failed
        loaded.failed = nil
        if failed == .older { loadOlder() } else { news.set() }
    }

    /// How many pages it asked for.
    private func refresh() async -> Int {
        guard isLive else { return 1 }
        let had = loaded.feed?.entries.count ?? 0
        let limit = isAtTop ? Self.page : min(max(had, Self.page), Self.largestPage)
        let page = await board.feed(of: collector, query, before: "", limit: limit)
        if Task.isCancelled { return 1 }
        if Reach(board.state, collector).isRemoved { return 1 }
        guard let page else {
            // Without a connection the board says so already, and this asks again by itself.
            if isLive { loaded.failed = .newest }
            return 1
        }
        var next = loaded
        next.feed = (next.feed ?? Feed()).withNewest(page, cut: isAtTop)
        next.failed = nil
        if next != loaded { loaded = next }
        return (limit + Self.page - 1) / Self.page
    }
}

/// The last lists that showed. What happened is never written down on this device.
@MainActor
public final class FeedDesks {
    private struct Subject: Hashable {
        var collector: Fingerprint
        var query: FeedQuery
    }

    private let board: any SessionBoard
    private let desks: LastFew<Subject, FeedDesk>

    public convenience init(_ board: any SessionBoard) { self.init(board, most: 4) }

    init(_ board: any SessionBoard, most: Int) {
        self.board = board
        desks = LastFew(most) { $0.isFollowed }
    }

    public func desk(of collector: Fingerprint, _ query: FeedQuery) -> FeedDesk {
        desks(Subject(collector: collector, query: query)) { FeedDesk(board, collector, query) }
    }
}
