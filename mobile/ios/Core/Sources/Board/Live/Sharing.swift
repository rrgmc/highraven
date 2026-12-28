import Meaning
import Observation

/// Work that goes on for as long as somebody follows it. Two views alike can show at once, and so can a view
/// and its form, and they need it only once.
@MainActor
final class SharedWork {
    private var tasks: [Task<Void, Never>] = []
    private var followers = 0

    var isFollowed: Bool { followers > 0 }

    /// Until its own task is canceled. The first one starts the work, and the last one ends it.
    func follow(_ start: () -> [Task<Void, Never>]) async {
        followers += 1
        if followers == 1 { tasks = start() }
        await Signal().wait()
        followers -= 1
        if followers > 0 { return }
        for task in tasks { task.cancel() }
        tasks = []
    }
}

/// Gives what `read` says now, and then each time that it says something else, until the task is canceled.
@MainActor
func watch<Value: Equatable>(_ read: () -> Value, _ take: (Value) -> Void) async {
    let changed = Signal()
    var last: Value?
    while !Task.isCancelled {
        let value = withObservationTracking(read) {
            // It is told before the change is made.
            Task { @MainActor in changed.set() }
        }
        if value != last {
            last = value
            take(value)
        }
        await changed.wait()
    }
}

/// Whether the board can answer for one collector, and since when. When it was loaded anew, what happened
/// before that is not known.
struct Reach: Equatable {
    var isLive: Bool
    /// This device was taken off its list, so nothing of it stays.
    var isRemoved: Bool
    var since: Instant?

    init(_ state: BoardState, _ collector: Fingerprint) {
        let isShown = state.collector?.fingerprint == collector
        isLive = isShown && state.isLive
        isRemoved = isShown && state.link == .removed
        since = state.dataAt
    }
}

/// The last ones that were asked for, so that one is there at once when its view comes back. One that is in
/// use stays.
@MainActor
final class LastFew<Key: Hashable, Value> {
    private let most: Int
    private let isInUse: (Value) -> Bool
    /// The newest last.
    private var kept: [(key: Key, value: Value)] = []

    init(_ most: Int, isInUse: @escaping (Value) -> Bool) {
        self.most = most
        self.isInUse = isInUse
    }

    func callAsFunction(_ key: Key, _ make: () -> Value) -> Value {
        let value: Value
        if let at = kept.firstIndex(where: { $0.key == key }) {
            value = kept.remove(at: at).value
        } else {
            value = make()
        }
        while kept.count >= most, let at = kept.firstIndex(where: { !isInUse($0.value) }) { kept.remove(at: at) }
        kept.append((key, value))
        return value
    }
}
