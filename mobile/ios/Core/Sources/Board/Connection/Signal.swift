/// Wakes whoever waits for it. Set while nobody waits, it wakes the next one at once.
@MainActor
final class Signal {
    private var isSet = false
    /// Each is told whether it was set.
    private var waiting: [Int: CheckedContinuation<Bool, Never>] = [:]
    private var count = 0

    func set() {
        isSet = waiting.isEmpty
        let woken = waiting
        waiting = [:]
        for one in woken.values { one.resume(returning: true) }
    }

    func clear() { isSet = false }

    /// Until it is set, or the task is cancelled.
    func wait() async {
        if isSet {
            isSet = false
            return
        }
        count += 1
        let number = count
        let wasSet = await withTaskCancellationHandler {
            await withCheckedContinuation { continuation in
                if Task.isCancelled {
                    continuation.resume(returning: false)
                } else {
                    waiting[number] = continuation
                }
            }
        } onCancel: {
            Task { @MainActor in waiting.removeValue(forKey: number)?.resume(returning: false) }
        }
        // A cancelled one waits for a moment longer, and must not take what is meant for the next.
        if wasSet && Task.isCancelled { set() }
    }

    func wait(atMost limit: Duration) async {
        _ = await withTimeLimit(limit) { await self.wait() }
    }
}
