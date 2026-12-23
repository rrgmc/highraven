import Foundation

private let maxTasks = 30
private let maxTask = 160

public enum TaskStatus: String, Sendable {
    case pending
    case inProgress = "in_progress"
    case completed
    case failed
}

/// One step of the list that an agent keeps of its work. Android calls it `Task`, a name that Swift has
/// taken.
public struct SessionTask: Hashable, Sendable {
    public var text: String
    public var status: TaskStatus
    /// Of one in progress.
    public var startedAt: Instant?

    public init(text: String, status: TaskStatus = .pending, startedAt: Instant? = nil) {
        self.text = text
        self.status = status
        self.startedAt = startedAt
    }

    public init(json: JSONObject) {
        text = cleanLine(json.text("text"), maxLength: maxTask)
        status = json.named("status") ?? .pending
        startedAt = status == .inProgress ? json.time("started_at") : nil
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("text", text)
        json.say("status", status.rawValue)
        json.say("started_at", startedAt)
        return json
    }

    /// Within the limits, and without those that have no text.
    static func list(from json: [JSONObject]) -> [SessionTask] {
        Array(json.map(SessionTask.init(json:)).filter { !$0.text.isEmpty }.prefix(maxTasks))
    }
}

extension [SessionTask] {
    public var completed: Int { count { $0.status == .completed } }

    /// Whether nothing is left to do: one that failed is not done, and is over.
    public var areOver: Bool { allSatisfy { $0.status == .completed || $0.status == .failed } }

    /// The one that is being worked on.
    public var current: SessionTask? { first { $0.status == .inProgress } }
}
