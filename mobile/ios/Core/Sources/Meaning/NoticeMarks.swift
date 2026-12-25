import Foundation

/// Which sessions sent a notification a short while ago, for the bell in their rows (docs/design.md, "A
/// session's line"). It goes by what the collector sent, whichever device showed it. The desktop has the same in
/// src/ui/data/NoticeMarks.h.
public struct NoticeMarks: Hashable, Sendable {
    /// In milliseconds: long enough to look up which session a notification was from.
    public static let shown: Int = 5 * 60 * 1000

    private struct Mark: Hashable {
        var notice: Notice
        /// The collector has said of the session what the notice says. Checks of a tag, or that are not required,
        /// are in no status, so that none says either when they are over.
        var wasTrue = false
    }

    /// By their IDs.
    private var marks: [Mark] = []
    /// Those that are over: an answer can be older than what the stream said.
    private var over: Set<Int> = []

    public init() {}

    /// One that the collector tells of.
    public mutating func add(_ notice: Notice, now: Instant) {
        if notice.sessionId.isEmpty || !notice.isNew(now) || over.contains(notice.id) { return }
        func isAboutSame(_ mark: Mark) -> Bool {
            mark.notice.sessionId == notice.sessionId && isSameMatter(mark.notice.kind, notice.kind)
        }
        // Known already, or older than what is known.
        if marks.contains(where: { isAboutSame($0) && $0.notice.id >= notice.id }) { return }
        marks.removeAll { isAboutSame($0) || !$0.notice.isNew(now) }
        marks.append(Mark(notice: notice))
        marks.sort { $0.notice.id < $1.notice.id }
    }

    /// Those that I acted on, on any device (docs/collector.md, "Handled on one device").
    public mutating func remove(_ notices: Set<Int>) {
        over.formUnion(notices)
        marks.removeAll { notices.contains($0.notice.id) }
    }

    /// What the collector lists. What it leaves out of that was handled while nobody listened.
    public mutating func take(_ listed: NoticeList, now: Instant) {
        let ids = Set(listed.notices.map(\.id))
        remove(Set(marks.map(\.notice.id).filter { $0 <= listed.newest && !ids.contains($0) }))
        for notice in listed.notices { add(notice, now: now) }
    }

    /// Takes away what is over, by the session with this ID as it is now: nil for one that is hidden or gone.
    public mutating func look(at id: String, _ session: Session?) {
        var ended: Set<Int> = []
        for at in marks.indices where marks[at].notice.sessionId == id {
            let kind = marks[at].notice.kind
            if !isSettled(kind, session) {
                marks[at].wasTrue = true
            } else if session == nil || kind != "ci_failed" || marks[at].wasTrue {
                ended.insert(marks[at].notice.id)
            }
        }
        if !ended.isEmpty { remove(ended) }
    }

    /// The same with all of the sessions that are not hidden, by their IDs.
    public mutating func look(at sessions: [String: Session]) {
        for id in Set(marks.map(\.notice.sessionId)) { look(at: id, sessions[id]) }
    }

    /// The newest that still counts.
    public func of(_ sessionId: String, now: Instant) -> Notice? {
        marks.last { $0.notice.sessionId == sessionId && $0.notice.isNew(now) }?.notice
    }
}

extension Notice {
    fileprivate func isNew(_ now: Instant) -> Bool {
        time.map { now.milliseconds - $0.milliseconds < NoticeMarks.shown } ?? false
    }
}
