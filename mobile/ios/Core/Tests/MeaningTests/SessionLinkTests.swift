import Meaning
import TestSupport
import Testing

@Suite struct SessionLinkTests {
    @Test(arguments: [
        ("highraven:session/claude:01ab", "claude:01ab"), ("highraven:session/claude%3A01ab", "claude:01ab"),
        ("HighRaven:Session/claude:01ab", "claude:01ab"), ("highraven:session/b%C3%BCro", "büro"),
        ("highraven:session/", ""), ("highraven:session/a%0Ab", ""), ("highraven:session/a%zz", ""),
        ("highraven:session/a%ff", ""), ("highraven:session/a%2", ""), ("highraven:session/büro", ""),
        ("highraven:session/" + String(repeating: "a", count: 1000), ""), ("highraven:pair?v=1", ""),
        ("https://example.com/session/a", ""),
    ])
    func readsTheSessionOfALink(_ link: String, _ id: String) {
        #expect(Session.id(ofLink: link) == id)
    }

    @Test func namesTheAccountOnlyWhereThereAreSeveral() {
        func session(_ agent: String, _ account: String) -> Session {
            changed(Session(id: "\(agent):\(account)")) { ($0.agent, $0.account) = (agent, account) }
        }
        let work = session("claude", "work")
        #expect(work.accountToOpenWith(among: [work, session("codex", "home"), session("claude", "")]) == "")
        #expect(work.accountToOpenWith(among: [work, session("claude", "home")]) == "work")
        #expect(session("claude", "").accountToOpenWith(among: [work]) == "")
    }
}
