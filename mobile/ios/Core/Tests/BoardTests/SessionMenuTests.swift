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
