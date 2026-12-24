/// Counts how often the parts of a screen are drawn, by name. What stands on a desk all day must not do
/// that without a reason. Only in a debug build, for `BoardLayoutTests`.
func drawn(_ what: String) {
    #if DEBUG
        Drawn.counts.withLock { $0[what, default: 0] += 1 }
    #endif
}

#if DEBUG
    import os

    enum Drawn {
        /// Layouts are worked out on other threads too.
        fileprivate static let counts = OSAllocatedUnfairLock<[String: Int]>(initialState: [:])

        /// Since the last time.
        static func take() -> [String: Int] {
            counts.withLock {
                defer { $0 = [:] }
                return $0
            }
        }
    }
#endif
