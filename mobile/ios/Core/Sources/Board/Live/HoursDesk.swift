import Meaning
import Observation

/// What is known of one request for the hours.
public struct LoadedHours: Hashable, Sendable {
    public enum Failure: Hashable, Sendable { case refused, noAnswer }

    /// The newest answer. One that failed leaves the one before.
    public var day: HoursDay?
    /// When it was asked for.
    public var at: Instant?
    /// Why the last try gave nothing. Nil when it did.
    public var failure: Failure?

    public init(day: HoursDay? = nil, at: Instant? = nil, failure: Failure? = nil) {
        self.day = day
        self.at = at
        self.failure = failure
    }
}

/// The days that a collector has, which are the same whatever is asked of it.
public struct KnownDays: Hashable, Sendable {
    public var today: LocalDate
    public var first: LocalDate

    public init(today: LocalDate, first: LocalDate) {
        self.today = today
        self.first = first
    }

    /// The newest first. Collectors keep some weeks, and a list to choose from has no use for more than a year.
    public var all: [LocalDate] {
        (0...366).lazy.map { today.adding(days: -$0) }.prefix { $0 >= first }.map { $0 }
    }
}

/// One day's hours of one collector, asked for as the desktop does: when something happened, and today's each
/// half a minute, as its working times go on. It asks for nothing unless somebody follows it.
@MainActor
@Observable
public final class HoursDesk {
    struct Timing {
        /// As the desktop's clock.
        var tick = Duration.seconds(30)
        /// Not more than one request in this time, however much happens.
        var rest = Duration.seconds(1)
    }

    public let collector: Fingerprint
    public let request: HoursRequest
    public private(set) var loaded = LoadedHours()

    @ObservationIgnored private let board: any SessionBoard
    @ObservationIgnored private let timing: Timing
    @ObservationIgnored private let clock: () -> Instant
    @ObservationIgnored private let answered: (HoursDay) -> Void
    @ObservationIgnored private let news = Signal()
    @ObservationIgnored private let work = SharedWork()

    init(
        _ board: any SessionBoard, _ collector: Fingerprint, _ request: HoursRequest, timing: Timing,
        clock: @escaping () -> Instant, answered: @escaping (HoursDay) -> Void
    ) {
        self.board = board
        self.collector = collector
        self.request = request
        self.timing = timing
        self.clock = clock
        self.answered = answered
    }

    var isFollowed: Bool { work.isFollowed }

    private var isLive: Bool { Reach(board.state, collector).isLive }

    /// Asks now, and then again and again, until the task is canceled, so for as long as it can be seen.
    public func follow() async { await work.follow(start) }

    private func start() -> [Task<Void, Never>] {
        news.clear()
        var tasks = [
            Task { [weak self, board, collector, news] in
                await watch({ Reach(board.state, collector) }) {
                    if $0.isLive { news.set() }
                    if $0.isRemoved { self?.loaded = LoadedHours() }
                }
            },
            Task { [board, news] in
                for await _ in board.activity() { news.set() }
            },
            Task { [weak self, news, timing] in
                while !Task.isCancelled {
                    await news.wait()
                    if Task.isCancelled { return }
                    await self?.ask()
                    try? await Task.sleep(for: timing.rest)
                }
            },
        ]
        if request.day == nil {
            tasks.append(
                Task { [news, timing] in
                    while !Task.isCancelled {
                        try? await Task.sleep(for: timing.tick)
                        news.set()
                    }
                })
        }
        return tasks
    }

    /// After a request that got nothing.
    public func tryAgain() {
        loaded.failure = nil
        news.set()
    }

    private func ask() async {
        guard isLive else { return }
        let at = clock()
        let answer = await board.hours(request)
        // Another collector can show by now, and this may be its answer.
        if Task.isCancelled || !isLive { return }
        switch answer {
        case .here(let day):
            loaded = LoadedHours(day: day, at: at)
            answered(day)
        case .refused: loaded.failure = .refused
        case .noAnswer: loaded.failure = .noAnswer
        }
    }
}

/// How a view of the hours stands. It is no setting: each start of the app begins with today.
public struct HoursPlace: Hashable, Sendable {
    /// Nil for today, whichever day that is by then.
    public var day: LocalDate?
    /// The names of the hours that show the times of their sessions.
    public var unfolded: Set<String> = []

    public init(day: LocalDate? = nil) { self.day = day }
}

/// The last days that showed, in memory alone, and what both layouts share of them.
@MainActor
@Observable
public final class HoursDesks {
    private struct Subject: Hashable {
        var collector: Fingerprint
        var request: HoursRequest
    }

    /// Of each view of the hours, by the name of its list.
    public var places: [String: HoursPlace] = [:]
    private var days: [Fingerprint: KnownDays] = [:]

    @ObservationIgnored private let board: any SessionBoard
    @ObservationIgnored private let timing: HoursDesk.Timing
    @ObservationIgnored private let clock: () -> Instant
    @ObservationIgnored private let desks: LastFew<Subject, HoursDesk>

    public convenience init(_ board: any SessionBoard) { self.init(board, timing: HoursDesk.Timing()) { .now } }

    init(_ board: any SessionBoard, timing: HoursDesk.Timing, most: Int = 16, clock: @escaping () -> Instant) {
        self.board = board
        self.timing = timing
        self.clock = clock
        desks = LastFew(most) { $0.isFollowed }
    }

    public func desk(of collector: Fingerprint, _ request: HoursRequest) -> HoursDesk {
        desks(Subject(collector: collector, request: request)) {
            HoursDesk(board, collector, request, timing: timing, clock: clock) { [weak self] day in
                guard let today = day.today else { return }
                let known = KnownDays(today: today, first: min(day.firstDay ?? today, today))
                if self?.days[collector] != known { self?.days[collector] = known }
            }
        }
    }

    /// By its last answer, to any request. Nil before there is one.
    public func days(of collector: Fingerprint) -> KnownDays? { days[collector] }
}
