import TestSupport
import Testing

@testable import Meaning

@Suite struct SubagentCases: CasesSuite {
    static let file = "subagents.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now"]) }

    @Test(arguments: try cases())
    func listsTheSubagents(_ one: SharedCase) throws {
        let subagents = Subagents(
            of: Session(json: one.input.object("session")), now: try #require(one.input.time("now")))
        var json: JSONObject = [:]
        json.say(
            "lines",
            subagents.lines.map { line in
                var json: JSONObject = [:]
                json.say("name", line.name)
                json.say("about", line.about)
                json.say("depth", line.depth)
                json.say("asks", line.asks)
                json.say("over", line.isOver)
                return json
            })
        json.say("others", subagents.others)
        one.expect(.object(json))
    }

    /// The last copy is read again at each start.
    @Test(arguments: try cases())
    func isTheSameWhenItWasWritten(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        #expect(Session(json: session.json) == session)
    }
}
