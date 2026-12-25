import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct SessionMenuTests {
    private let board = SampleBoard()
    private let details: SessionDesk
    private let menu: MenuDesk
    private let session: Session

    init() throws {
        details = SessionDesk(board, rest: .milliseconds(5)) { SampleBoard.now }
        menu = MenuDesk(board, details: details)
        session = try #require(SampleBoard.connected.data.sessions.first)
    }

    @Test func offersAChangeOnlyWithAConnectionAndOneAtATime() {
        let offer = MenuOffer(SampleBoard.connected)
        #expect(offer.canChange(underWay: nil))
        #expect(!offer.canChange(underWay: .archive(true)))
        #expect(!MenuOffer(SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer))).canChange(underWay: nil))
        #expect(!MenuOffer().canChange(underWay: nil))
    }

    @Test func offersPillsWhereThereAreSome() {
        #expect(!MenuOffer(SampleBoard.connected).hasPills(session), "a collector that is too old for them")
        let offer = MenuOffer(changed(SampleBoard.connected) { $0.data.looks = PillLooks() })
        #expect(offer.hasPills(session))
        #expect(!offer.hasPills(Session(id: "claude:9")), "it has no project, machine or account")
    }

    /// Of names that no app knows.
    private let levels = AttentionChoices(
        levels: [
            AttentionChoice(id: "loud", name: "Loud"), AttentionChoice(id: "usual", name: "Usual", isDefault: true),
            AttentionChoice(id: "asleep", name: "Asleep"),
        ], switches: [AttentionChoice(id: "starred", name: "Starred"), AttentionChoice(id: "ours", name: "Ours")])

    @Test func offersTheLevelsInTheirOrderWithATickAtTheOneThatIsSo() {
        #expect(MenuOffer(SampleBoard.connected).levels(of: session).isEmpty, "a collector that is too old for them")
        #expect(MenuOffer(SampleBoard.connected).switches(of: session).isEmpty)
        let offer = MenuOffer(changed(SampleBoard.connected) { $0.data.attention = levels })
        let usual = offer.levels(of: session)
        #expect(usual.map(\.choice.name) == ["Loud", "Usual", "Asleep"])
        #expect(usual.map(\.isChosen) == [false, true, false], "a session that I said nothing of")
        #expect(usual.map(\.change) == [.setLevel("loud"), nil, .setLevel("asleep")])
        let asleep = changed(session) { $0.attention = SessionAttention(level: "asleep") }
        #expect(offer.levels(of: asleep).map(\.change) == [.setLevel("loud"), .setLevel("usual"), nil])
        // Of a newer collector, or one that is gone: it can still get any of these.
        let unknown = changed(session) { $0.attention = SessionAttention(level: "later_on") }
        #expect(offer.levels(of: unknown).allSatisfy { !$0.isChosen && $0.change != nil })
    }

    @Test func offersEachSwitchForItself() {
        let offer = MenuOffer(changed(SampleBoard.connected) { $0.data.attention = levels })
        let mine = changed(session) { $0.switches = ["ours", "later_on"] }
        #expect(offer.switches(of: mine).map(\.isChosen) == [false, true])
        #expect(offer.switches(of: mine).map(\.change) == [.setSwitch("starred", true), .setSwitch("ours", false)])
    }

    @Test func aNoteGoesToTheLevelThatTheSessionHasByNow() {
        #expect(session.noteChange(typed: "The vendor") == nil, "the default level has none")
        let held = changed(session) { $0.attention = SessionAttention(level: "asleep", note: "The vendor") }
        #expect(held.noteChange(typed: " The  vendor\n") == nil, "it is the same")
        #expect(held.noteChange(typed: "The bank ") == .setLevel("asleep", note: "The bank"))
        #expect(held.noteChange(typed: " ") == .setLevel("asleep", note: ""))
        let long = String(repeating: "x", count: 201)
        #expect(held.noteChange(typed: long) == .setLevel("asleep", note: String(long.dropLast())))
    }

    @Test func aPageFollowsItsSession() throws {
        menu.open(.categories, for: session)
        let page = try #require(menu.page)
        board.state.data.sessions[0].title = "New"
        #expect(menu.session(of: page)?.title == "New")
        // Archived elsewhere.
        board.state.data.sessions = []
        #expect(menu.session(of: page) == nil)
        #expect(menu.isHere(page))
        board.state.data.archived = [changed(session) { $0.isArchived = true }]
        #expect(menu.session(of: page)?.isArchived == true)
    }

    @Test func theDetailsHaveAnArchivedOneToo() async throws {
        let archived = changed(session) { $0.isArchived = true }
        board.state.data.sessions = []
        board.sessions = { _ in .here(archived) }
        details.open(SessionTarget(session.id))
        try await waitUntil("it is there") { details.open?.found == .here }
        menu.open(.categories, for: archived)
        #expect(menu.session(of: try #require(menu.page)) == archived)
        details.close()
        #expect(menu.session(of: try #require(menu.page)) == nil)
    }

    @Test func anotherCollectorIsAnotherMatter() throws {
        menu.open(.pills, for: session)
        let page = try #require(menu.page)
        board.state.collector = ShownCollector(fingerprint: fingerprint("f"), name: "Office")
        #expect(!menu.isHere(page))
        #expect(menu.session(of: page) == nil)
    }

    @Test func closesOnlyItsOwnPage() throws {
        menu.open(.pills, for: session)
        let first = try #require(menu.page)
        menu.open(.pills, for: session)
        menu.close(first)
        #expect(menu.page != nil && menu.page != first)
        menu.close()
        #expect(menu.page == nil)
        board.state = SampleBoard.notPaired
        menu.open(.pills, for: session)
        #expect(menu.page == nil)
    }
}
