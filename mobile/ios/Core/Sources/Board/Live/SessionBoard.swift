import Foundation
import Meaning
import Observation

/// What the screens show: the board of the shown collector, one copy for all of them. `LiveBoard` is
/// the real one, and `SampleBoard` has invented data for previews and tests. Android calls it `Board`,
/// which is the name of this module.
///
/// A view that reads `state` is drawn again when it changes.
@MainActor
public protocol SessionBoard: AnyObject, Observable {
    var state: BoardState { get }

    /// The shown collector's, as they come from now on. One can come again after a lost connection.
    func notices() -> AsyncStream<CollectorNews>

    /// Each time from now on that something was added to the timelines, of any session.
    func activity() -> AsyncStream<Void>

    /// Does not wait for the next try, as when the app may have been let onto the local network.
    func tryNow()

    /// A page of a session's timeline, the newest without `before`, which is the `more` of the page
    /// before it. Nil when the collector does not answer now, or has no such session.
    func history(of sessionId: String, before: String) async -> SessionHistory?

    /// A page of what happened in all sessions, the newest without `before`, which is the `more` of the
    /// page before it. Nil when `collector` does not answer now, or another one shows.
    func feed(of collector: Fingerprint, _ query: FeedQuery, before: String, limit: Int) async -> ActivityPage?

    /// A day's hours, as the collector works them out now.
    func hours(_ request: HoursRequest) async -> HoursAnswer

    /// One session as the collector has it now, also an archived one, which `state` does not have.
    func session(_ sessionId: String) async -> FoundSession

    /// Until its task is canceled, the collector is asked for the archived sessions too
    /// (`BoardData.archived`).
    func keepArchived() async

    /// Asks once for a change of a session, only of `collector`, as the same ID can mean another session
    /// elsewhere. `state` changes when the collector tells of it, before or after this answers.
    func change(_ sessionId: String, of collector: Fingerprint, _ change: SessionChange) async -> ChangeAnswer

    /// Asks once for another look of a pill, for everyone who uses `collector`. `state` changes as after
    /// `change`.
    func setLook(_ chosen: ChosenLook, of collector: Fingerprint) async -> LookAnswer
}

public enum LookAnswer: Hashable, Sendable {
    /// It is made. The stream tells of it.
    case done
    /// A secondary copies the looks from its primary, where they are changed.
    case readOnly
    /// It answered with another error.
    case refused
    /// Whether it was made is not known when the connection broke after it was sent.
    case noAnswer
}

public enum HoursAnswer: Hashable, Sendable {
    case here(HoursDay)
    /// It answers, but not with this.
    case refused
    /// It does not answer now.
    case noAnswer
}

public enum FoundSession: Hashable, Sendable {
    case here(Session)
    /// The collector knows none with that ID.
    case unknown
    /// It does not answer now.
    case noAnswer
}

/// What a viewer may change of a session (docs/protocol.md, "A viewer's token").
public enum SessionChange: Hashable, Sendable {
    case archive(Bool)
    /// Of this session alone: 0 is Uncategorized, and nil follows the project's default again.
    case setCategory(Int?)
    /// For later: it no longer counts as one that needs me. With what it waits for, and nil takes it back.
    case setAside(String?)
    /// How much it may disturb me, by the ID that the collector gave. Without a note, a session that has the
    /// level already keeps its own, and an empty one removes it.
    case setLevel(String, note: String? = nil)
    /// One of the collector's switches, by its ID.
    case setSwitch(String, Bool)
    /// Of mine, which only High Raven shows. Nil is its agent's own again.
    case setTitle(String?)

    /// The last part of its path.
    var path: String {
        switch self {
        case .archive: "archived"
        case .setCategory: "category"
        case .setAside: "aside"
        case .setLevel: "attention"
        case .setSwitch: "switches"
        case .setTitle: "title"
        }
    }

    var body: JSONObject {
        switch self {
        case .archive(let isArchived): ["archived": .bool(isArchived)]
        case .setCategory(let category): ["category": category.map(JSON.integer) ?? .null]
        case .setAside(let wait): ["wait": wait.map(JSON.text) ?? .null]
        case .setLevel(let level, nil): ["level": .text(level)]
        case .setLevel(let level, let note?): ["level": .text(level), "note": .text(note)]
        case .setSwitch(let id, let isOn): [id: .bool(isOn)]
        case .setTitle(let title): ["title": title.map(JSON.text) ?? .null]
        }
    }
}

public enum ChangeAnswer: Hashable, Sendable {
    /// It is made. The stream tells of it as of any other change.
    case done
    /// The collector does not know the session, or the category, any more.
    case unknown
    /// The session waits for something else by now, which I have not seen.
    case outdated
    /// It answered with another error.
    case refused
    /// Whether it was made is not known when the connection broke after it was sent.
    case noAnswer
}

/// What a collector says of its notices.
public enum CollectorNews: Hashable, Sendable {
    case notice(CollectorNotice)
    /// The IDs of those that I acted on at some device.
    case handled(Set<Int>, of: Fingerprint)
}

/// A notice, and whose it is: its ID says nothing without that.
public struct CollectorNotice: Hashable, Sendable {
    public var collector: Fingerprint
    public var notice: Notice

    public init(collector: Fingerprint, notice: Notice) {
        self.collector = collector
        self.notice = notice
    }
}
