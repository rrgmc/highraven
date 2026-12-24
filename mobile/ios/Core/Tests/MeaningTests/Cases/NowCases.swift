import Meaning
import TestSupport
import Testing

@Suite struct NowCases: CasesSuite {
    static let file = "mobile/now.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["sessions"]) }

    private func given(_ one: SharedCase) -> [Session] { one.input.objects("sessions").map(Session.init(json:)) }

    @Test(arguments: try cases())
    func ordersTheCards(_ one: SharedCase) {
        let now = NowList(given(one))
        func ids(_ sessions: [Session]) -> JSON { .list(sessions.map { .text($0.id) }) }
        one.expect(
            .object([
                "depend_on_me": ids(now.dependOnMe), "working": ids(now.working), "to_finish": ids(now.toFinish),
                "idle": ids(now.idle),
            ]))
    }

    /// The collector sends them in any order.
    @Test(arguments: try cases())
    func isTheSameFromAnotherOrder(_ one: SharedCase) {
        #expect(NowList(given(one)) == NowList(given(one).reversed()))
    }

    /// The number of the cards is the one that the desktop's tray says.
    @Test(arguments: try cases())
    func hasACardForWhatDependsOnMe(_ one: SharedCase) {
        #expect(Set(given(one).filter { !$0.isArchived && $0.dependsOnMe }) == Set(NowList(given(one)).dependOnMe))
    }
}
