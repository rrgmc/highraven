/// Gives what is sent to everyone who listens at that moment.
@MainActor
final class Broadcast<Value: Sendable> {
    private var listeners: [Int: AsyncStream<Value>.Continuation] = [:]
    private var count = 0
    private let most: Int

    /// Of what a listener has not taken yet, it keeps the newest.
    init(keeping most: Int) {
        self.most = most
    }

    func listen() -> AsyncStream<Value> {
        count += 1
        let number = count
        let (stream, continuation) = AsyncStream.makeStream(of: Value.self, bufferingPolicy: .bufferingNewest(most))
        listeners[number] = continuation
        continuation.onTermination = { [weak self] _ in
            Task { @MainActor in self?.listeners[number] = nil }
        }
        return stream
    }

    func send(_ value: Value) {
        for listener in listeners.values { listener.yield(value) }
    }
}
