/// One of the accounts that sessions run under. Two can have one name, and are then shown as one.
public struct Account: Hashable, Sendable {
    /// Where it is signed in: "~/.claude-work" of a machine.
    public struct Place: Hashable, Sendable {
        public var machine: String
        public var place: String

        public init(machine: String, place: String) {
            self.machine = machine
            self.place = place
        }
    }

    public var id: String
    public var agent: String
    /// Mine; empty while it has none.
    public var name: String
    public var places: [Place]

    public init(id: String, agent: String, name: String, places: [Place] = []) {
        self.id = id
        self.agent = agent
        self.name = name
        self.places = places
    }

    public init(json: JSONObject) {
        id = json.text("id")
        agent = json.text("agent")
        name = json.text("name")
        places = json.objects("places").map { Place(machine: $0.text("machine"), place: $0.text("place")) }
    }

    /// The answer of `GET /accounts`, the last active first.
    public static func list(from answer: JSONObject) -> [Account] {
        answer.objects("accounts").map(Account.init(json:))
    }
}

extension [Account] {
    /// Whether these are more than one as pills show them: those of one name are one, and so are all those without a
    /// name.
    public var areSeveral: Bool { Set(map { Letters($0.name) }).count > 1 }
}
