import Meaning
import TestSupport
import Testing

/// What the form offers, and what its taps make of the settings.
@Suite struct FilterFormTests {
    private typealias Field = SessionFilter.Field

    private let sessions = [
        #"{"id": "1", "state": "ready", "project": "shop", "machine": "desk", "account": "work", "agent": "claude"}"#,
        #"{"id": "2", "state": "working", "project": "Docs", "machine": "desk", "agent": "claude"}"#,
        #"{"id": "3", "state": "working", "machine": "laptop", "account": "home", "agent": "claude"}"#,
    ].map { Session(json: json($0)) }
    private let categories = Categories(categories: [
        OwnCategory(id: 7, name: "Work", colour: "#4a7bd0"), OwnCategory(id: 2, name: "Home", colour: "#198754"),
    ])
    private var values: FilterValues { FilterValues(sessions: sessions, categories: categories) }

    private func texts(_ field: FilterField) -> [String] { values.values(of: field, in: SessionFilter()).map(\.value) }

    @Test func offersWhatThereIs() {
        #expect(texts(.state) == ["needs_input", "error", "working", "background", "idle", "ended", "unknown"])
        #expect(texts(.status) == StatusKind.allCases.map(\.rawValue))
        #expect(texts(.category) == ["Work", "Home", ""], "in my order, and Uncategorized")
        #expect(texts(.project) == ["", "Docs", "shop"], "by their letters, whatever their case")
        #expect(texts(.machine) == ["desk", "laptop"])
        #expect(texts(.account) == ["", "home", "work"])
    }

    @Test func theAgentIsAskedForOnlyWhenThereAreSeveral() {
        #expect(!values.offers(.agent, in: SessionFilter()))
        #expect(values.offers(.agent, in: changed(SessionFilter()) { $0.agent.exclude = ["codex"] }))
        let codex = changed(Session(id: "4")) { $0.agent = "codex" }
        #expect(FilterValues(sessions: sessions + [codex], categories: categories).offers(.agent, in: SessionFilter()))
        let nothing = FilterValues(sessions: [], categories: Categories())
        #expect(FilterField.allCases.filter { !nothing.offers($0, in: SessionFilter()) } == [.agent])
    }

    @Test func aChosenValueThatNothingHasStaysAndIsMarked() {
        let filter = changed(SessionFilter()) {
            $0.project = Field(include: ["shop", "old"], exclude: ["older"])
            $0.category = Field(include: ["work", "Attic"])
        }
        func value(_ value: String, isGone: Bool = false) -> FilterValue { FilterValue(value: value, isGone: isGone) }
        #expect(
            values.values(of: .project, in: filter)
                == [value(""), value("Docs"), value("shop"), value("old", isGone: true), value("older", isGone: true)])
        #expect(
            values.values(of: .category, in: filter)
                == [value("Work"), value("Home"), value(""), value("Attic", isGone: true)],
            "a category whatever its case")
        // Also when it was just let go of.
        #expect(values.values(of: .project, in: SessionFilter(), seen: ["old"]).last?.value == "old")
        #expect(categories.missing(from: filter) == ["Attic"])
    }

    @Test func aTapGoesFromAnyToOnlyToNot() {
        var filter = changed(SessionFilter()) { $0.category.include = ["work"] }
        func tap(_ field: FilterField, _ value: String) -> Choice {
            filter.choose(field, value, filter.choice(of: field, value).next)
            return filter.choice(of: field, value)
        }
        #expect(tap(.project, "shop") == .only)
        #expect(tap(.project, "") == .only)
        #expect(filter.project.include == ["shop", ""])
        #expect(tap(.project, "shop") == .not)
        #expect(filter.project == Field(include: [""], exclude: ["shop"]))
        #expect(tap(.project, "shop") == .any)
        #expect(tap(.category, "Work") == .not)
        #expect(filter.category == Field(exclude: ["Work"]))
    }

    /// They read as one, and a filter takes both for either.
    @Test func idleStandsForReadyToo() {
        var filter = changed(SessionFilter()) { $0.state.include = ["ready"] }
        #expect(filter.choice(of: .state, "idle") == .only)
        #expect(!values.values(of: .state, in: filter).contains { $0.isGone })
        filter.choose(.state, "idle", .any)
        #expect(filter.state == Field())
    }

    @Test func anAgeOfAnotherVersionIsAmongTheAges() {
        func hours(_ current: Int) -> [Double] {
            changed(SessionFilter()) { $0.maxAge = .seconds(current * 3600) }.ages.map { $0 / .seconds(3600) }
        }
        #expect(hours(0) == [0, 1, 4, 24, 72, 168, 720])
        #expect(hours(2) == [0, 1, 2, 4, 24, 72, 168, 720])
    }

    @Test func eachLevelOffersWhatTheOuterOnesDoNotHave() {
        let outer: [GroupLevel] = [.category, .project, .machine]
        #expect(outer.choices(at: 0) == GroupLevel.allCases)
        #expect(outer.choices(at: 1) == [.project, .machine, .account, .status, .state, .agent])
        #expect(outer.with(.machine, at: 0) == [.machine, .project], "one from further in comes out")
        #expect(outer.with(.state, at: 3) == [.category, .project, .machine, .state])
        #expect(outer.with(.project, at: 1) == outer, "the same one again changes nothing")
        #expect(outer.with(nil, at: 1) == [.category])
        #expect(outer.with(nil, at: 0) == [])
    }
}
