import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct FeedTests {
    private let start = time("2026-12-01T10:00:00Z")

    private func entry(_ number: Int, _ kind: ActivityKind = .summary) -> Activity {
        changed(Activity()) {
            $0.cursor = "\(number)"
            $0.time = start.adding(seconds: 60 * number)
            $0.kind = kind
            $0.sessionId = "claude:1"
        }
    }

    /// Newest first.
    private func page(_ numbers: ClosedRange<Int>, more: String = "") -> ActivityPage {
        ActivityPage(entries: numbers.reversed().map { entry($0) }, more: more)
    }

    private func cursors(_ feed: Feed) -> [Int] { feed.entries.compactMap { Int($0.cursor) } }

    private var loaded: Feed { Feed().withNewest(page(7...9, more: "7")).withOlder(page(4...6, more: "4")) }

    @Test func whatIsOlderStaysBelowTheNewestPage() {
        let next = loaded.withNewest(page(8...10, more: "8"))
        #expect(cursors(next) == (4...10).reversed() && next.more == "4")
    }

    /// A late event writes the entries of its session anew.
    @Test func whatTheNewestPageDoesNotHaveAnyMoreIsGone() {
        let next = loaded.withNewest(ActivityPage(entries: [entry(9), entry(7)], more: "7"))
        #expect(cursors(next) == [9, 7, 6, 5, 4])
    }

    @Test func theListBeginsAnewWhenTheTwoDoNotMeet() {
        let next = loaded.withNewest(page(18...20, more: "18"))
        #expect(cursors(next) == [20, 19, 18] && next.more == "18")
        // This page is all that there is.
        #expect(cursors(loaded.withNewest(page(8...9))) == [9, 8])
        #expect(cursors(loaded.withNewest(ActivityPage())).isEmpty)
    }

    @Test func atTheTopOnlyTheNewestPageIsKept() {
        let next = loaded.withNewest(page(7...9, more: "7"), cut: true)
        #expect(cursors(next) == [9, 8, 7] && next.more == "7")
    }

    @Test func anEntryIsThereOnce() {
        let next = Feed().withNewest(page(7...9, more: "7")).withOlder(page(5...8))
        #expect(cursors(next) == [9, 8, 7, 6, 5] && next.more == "")
    }

    @Test func itHoldsOnlySoMuch() {
        let full = Feed().withNewest(page(1...Feed.most, more: "1"))
        #expect(full.isFull)
        let next = full.withNewest(page(Feed.most...(Feed.most + 10), more: "\(Feed.most)"))
        #expect(next.entries.count == Feed.most)
        // The next page would go on from its last one.
        #expect(next.more == "11")
    }

    @Test func aDayThatComesTwiceHasTwoKeys() {
        let rows = Feed(entries: [entry(2), entry(-900), entry(1)]).rows(in: .gmt)
        #expect(rows.count == 6)
        #expect(Set(rows.map(\.id)).count == 6)
    }

    private func rows(_ numbers: Int...) -> [Feed.Row] { numbers.map { .entry(Feed.Line(entry: entry($0))) } }

    @Test func onlyMoreAtTheEndComesInDuringAScroll() {
        #expect(rows(3, 2, 1).goesOn(from: rows(3, 2)))
        #expect(!rows(4, 3, 2).goesOn(from: rows(3, 2)))
        #expect(!rows(3).goesOn(from: rows(3, 2)))
    }

    @Test func theNextRowTakesThePlaceOfOneThatWent() {
        let before = rows(5, 4, 3, 2, 1)
        #expect(rows(6, 5, 4, 3).place(of: 2, from: before) == nil, "it is still there")
        #expect(rows(6, 5, 4, 2, 1).place(of: 2, from: before) == 3)
        #expect(rows(6, 5).place(of: 2, from: before) == 1, "nothing after it")
        #expect(rows(6, 5).place(of: 4, from: before) == 1)
        #expect([Feed.Row]().place(of: 2, from: before) == nil)
        #expect(rows(6).place(of: 9, from: before) == nil)
    }

    @Test func aQuestionAsksForMeUntilItIsAnswered() {
        let asked = changed(entry(1, .need)) { ($0.state, $0.reason) = (.needsInput, "approval") }
        let open = Feed.Line(entry: asked)
        #expect(open.isForMe && Texts.feed(open, in: .gmt) == "Needs approval")
        let over = Feed.Line(entry: asked, waited: 300)
        #expect(!over.isForMe && Texts.feed(over, in: .gmt) == "Waited 5 min")
        #expect(!Feed.Line(entry: entry(1, .steps)).isForMe)
    }

    /// The plan itself never leaves its computer. A summary is one line here.
    @Test func whatAnEntrySaysBesides() {
        let notice = changed(Activity()) { ($0.kind, $0.reason) = (.notice, "plan") }
        #expect(notice.longText(in: .gmt) == "Plan to approve")
        let asked = changed(notice) { ($0.reason, $0.question) = ("question", "Which one?") }
        #expect(asked.longText(in: .gmt) == "Which one?")
        let summary = changed(Activity()) { ($0.kind, $0.summary) = (.summary, "It works\n• Tests next") }
        #expect(summary.longText(in: .gmt) == "It works • Tests next")
    }

    /// The feed leaves out a notice of what a session says itself.
    @Test func theNotificationsHaveEachNotice() {
        let notices = Feed(entries: [2, 1].map { number in changed(entry(number, .notice)) { $0.detail = "stuck" } })
        #expect(notices.notices(in: .gmt).count == 3)
        #expect(notices.rows(in: .gmt).isEmpty)
    }

    @Test func whatAsksForMe() {
        #expect(["stuck", "error", "ready_to_merge"].allSatisfy { Notice.isForMe(kind: $0) })
        #expect(!["pr_merged", "all_merged", "not_landed", "later"].contains { Notice.isForMe(kind: $0) })
    }

    @Test func theSettingsAreTheDesktopsAndKeepWhatIsNotKnown() {
        #expect(FeedSettings().json == [:])
        let stored = json(
            """
            {"filter": {"mood": {"include": ["calm"]}}, "dashboard_filter": false, "count": 5,
             "columns": ["mood", "machine"], "size": 3}
            """)
        let settings = FeedSettings(json: stored)
        #expect(settings.columns == [.machine])
        #expect(settings.json == stored)
        let filtered = changed(settings) { $0.filter = changed(SessionFilter()) { $0.maxAge = .seconds(3600) } }
        #expect(filtered.json["columns"] == stored["columns"])
        #expect(filtered.json.object("filter") == json(#"{"mood": {"include": ["calm"]}, "max_age_seconds": 3600}"#))
        // The desktop's order, whatever came first.
        let both = changed(settings) { $0.setColumn(.account, isShown: true) }
        #expect(both.json.texts("columns") == ["machine", "account"])
        let none = changed(both) {
            $0.setColumn(.machine, isShown: false)
            $0.setColumn(.account, isShown: false)
        }
        #expect(none.json == changed(stored) { $0["columns"] = nil })
    }

    @Test func theFilterIsSentAsTheDesktopSendsIt() {
        #expect(FeedQuery().parameters == ["details": "1"])
        #expect(FeedQuery(onlyNotices: true).parameters == ["kind": "notice"])
        // What only a newer version knows is for the view alone: this one could not say that it filters by it.
        let filter = SessionFilter(
            json: json(#"{"mood": {"include": ["calm"]}, "project": {"exclude": ["example/shop"]}}"#))
        #expect(FeedQuery(filter: filter).parameters == ["details": "1", "filter": #"{"project":{"exclude":["example/shop"]}}"#])
    }
}
