/// One of my own labels for sessions. Android calls it `Category`, a name that Objective-C has taken.
public struct OwnCategory: Hashable, Sendable {
    public var id: Int
    public var name: String
    /// "#rrggbb"
    public var colour: String

    public init(id: Int, name: String, colour: String) {
        self.id = id
        self.name = name
        self.colour = colour
    }

    public init(json: JSONObject) {
        id = json.integer("id")
        name = json.text("name")
        colour = json.text("colour")
    }
}

/// What `GET /categories` and the stream give: every category in my order, and the projects' defaults.
public struct Categories: Hashable, Sendable {
    public var categories: [OwnCategory]
    /// Project to the ID of its default category.
    public var projects: [String: Int]

    public init(categories: [OwnCategory] = [], projects: [String: Int] = [:]) {
        self.categories = categories
        self.projects = projects
    }

    public init(json: JSONObject) {
        categories = json.objects("categories").map(OwnCategory.init(json:))
        let defaults = json.object("projects")
        projects = Dictionary(uniqueKeysWithValues: defaults.keys.map { ($0, defaults.integer($0)) })
    }

    /// "Uncategorized" for 0, and empty for one that is not there any more.
    public func name(of id: Int) -> String {
        id == 0 ? Texts.uncategorized : categories.first { $0.id == id }?.name ?? ""
    }

    /// What the sessions of a project have that have none of their own.
    public func defaultName(for project: String) -> String { name(of: projects[project] ?? 0) }
}

public enum CategorySource: String, Sendable {
    /// Uncategorized, since nothing says otherwise.
    case nothing = "none"
    /// The project's default.
    case project
    /// Put there by hand, which may also be Uncategorized.
    case manual
}

/// The category that counts for a session.
public struct SessionCategory: Hashable, Sendable {
    /// 0 is Uncategorized.
    public var id: Int
    public var name: String
    public var colour: String
    public var source: CategorySource

    public init(id: Int = 0, name: String = "", colour: String = "", source: CategorySource = .nothing) {
        self.id = id
        self.name = name
        self.colour = colour
        self.source = source
    }

    public init(json: JSONObject) {
        id = json.integer("id")
        name = json.text("name")
        colour = json.text("colour")
        source = json.named("source") ?? .nothing
    }

    /// What was put there by hand, and so the change that would make it what it is. Nil for the project's
    /// default.
    public var chosen: Int? { source == .manual ? id : nil }

    public var json: JSONObject {
        var json: JSONObject = ["id": .integer(id), "source": .text(source.rawValue)]
        json.say("name", name)
        json.say("colour", colour)
        return json
    }
}
