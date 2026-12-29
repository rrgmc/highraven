import Meaning
import TestSupport
import Testing

/// What the form offers, and what its taps make of the settings.
@Suite struct FilterFormTests {
    private typealias Field = SessionFilter.Field

    private let sessions = [
        #"{"id": "1", "state": "finished", "project": "shop", "machine": "desk", "account": "work", "agent": "claude"}"#,
        #"{"id": "2", "state": "working", "project": "Docs", "machine": "desk", "agent": "claude"}"#,
        #"{"id": "3", "state": "working", "machine": "laptop", "account": "home", "agent": "claude"}"#,
    ].map { Session(json: json($0)) }
    private let categories = Categories(categories: [
        OwnCategory(id: 7, name: "Work", color: "#4a7bd0"), OwnCategory(id: 2, name: "Home", color: "#198754"),
    ])
    /// Of names that no version knows.
    private let levels = AttentionChoices(
        levels: [
            AttentionChoice(id: "loud", name: "Loud"), AttentionChoice(id: "usual", name: "Usual", isDefault: true),
            AttentionChoice(id: "asleep", name: "Asleep"),
        ], switches: [AttentionChoice(id: "starred", name: "Starred")])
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

    @Test func projectsAreInTheOrderOfTheirShortNames() {
        let sessions = ["example/zoo", "sample/shop", "example/shop", "notes", ""].enumerated().map { at, project in
            Session(json: ["id": .text("\(at)"), "project": .text(project)])
        }
        let values = FilterValues(sessions: sessions, categories: Categories())
        #expect(
            values.values(of: .project, in: SessionFilter()).map(\.value)
                == ["", "notes", "example/shop", "sample/shop", "example/zoo"])
    }

    @Test func anOldProjectIsOnlyThereWhileItIsChosen() {
        let some = FilterValues(sessions: sessions, categories: categories, oldProjects: ["Docs"])
        #expect(some.values(of: .project, in: SessionFilter()).map(\.value) == ["", "shop"])
        let filter = changed(SessionFilter()) { $0.project = Field(include: ["Docs", "gone"]) }
        #expect(
            some.values(of: .project, in: filter) == [
                FilterValue(value: "", isGone: false), FilterValue(value: "shop", isGone: false),
                FilterValue(value: "Docs", isGone: false), FilterValue(value: "gone", isGone: true),
            ])
    }

    @Test func theAgentIsAskedForOnlyWhenThereAreSeveral() {
        #expect(!values.offers(.agent, in: SessionFilter()))
        #expect(values.offers(.agent, in: changed(SessionFilter()) { $0.agent.exclude = ["codex"] }))
        let codex = changed(Session(id: "4")) { $0.agent = "codex" }
        #expect(FilterValues(sessions: sessions + [codex], categories: categories).offers(.agent, in: SessionFilter()))
        let nothing = FilterValues(sessions: [], categories: Categories())
        #expect(FilterField.allCases.filter { !nothing.offers($0, in: SessionFilter()) } == [.attention, .switches, .agent])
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

    @Test func theTwoTabsHaveEveryField() {
        #expect(FilterPart.state.fields == [.state, .active, .status, .attention, .switches])
        #expect(FilterPart.place.fields == [.category, .project, .machine, .account, .agent])
        for field in FilterField.allCases {
            let filter = changed(SessionFilter()) { $0.choose(field, "x", .not) }
            #expect(FilterPart.allCases.filter { $0.isSet(in: filter) }.flatMap(\.fields).contains(field), "\(field)")
        }
        #expect(!FilterPart.allCases.contains { $0.isSet(in: SessionFilter()) })
        let recent = changed(SessionFilter()) { $0.maxAge = .seconds(3600) }
        #expect(FilterPart.state.isSet(in: recent) && !FilterPart.place.isSet(in: recent))
    }

    /// The sessions go on changing behind the form.
    @Test func anOpenFormKeepsItsValues() {
        var filter = changed(SessionFilter()) { $0.machine.include = ["attic"] }
        var offered = OfferedValues(values, filter)
        func machines() -> [FilterValue] { offered.values(of: .machine, in: filter) }
        let attic = FilterValue(value: "attic", isGone: true)
        #expect(machines().last == attic)
        filter.choose(.machine, "attic", .any)
        #expect(machines().last == attic, "it does not go under the finger")

        filter.choose(.machine, "laptop", .only)
        filter.choose(.agent, "codex", .only)
        offered.renew(FilterValues(sessions: Array(sessions.prefix(2)), categories: categories), filter)
        filter = SessionFilter()
        #expect(machines().map(\.value) == ["desk", "attic", "laptop"])
        #expect(machines().map(\.isGone) == [false, true, true])
        #expect(offered.offers(.agent, in: filter), "its field stays too")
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
        var filter = changed(SessionFilter()) { $0.state.include = ["finished"] }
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
        #expect(outer.choices(at: 1) == [.project, .machine, .account, .status, .state, .attention, .agent])
        #expect(outer.with(.machine, at: 0) == [.machine, .project], "one from further in comes out")
        #expect(outer.with(.state, at: 3) == [.category, .project, .machine, .state])
        #expect(outer.with(.project, at: 1) == outer, "the same one again changes nothing")
        #expect(outer.with(nil, at: 1) == [.category])
        #expect(outer.with(nil, at: 0) == [])
        #expect(outer.level(at: 2) == .machine && outer.level(at: 3) == nil)
        #expect([GroupLevel]().levelsOffered == 1 && outer.levelsOffered == 4)
        #expect(GroupLevel.allCases.levelsOffered == GroupLevel.allCases.count)
    }

    @Test func theAttentionIsOfferedAsTheCollectorHasIt() {
        #expect(!values.offers(.attention, in: SessionFilter()) && !values.offers(.switches, in: SessionFilter()))
        let some = FilterValues(sessions: sessions, categories: categories, attention: levels)
        #expect(some.offers(.attention, in: SessionFilter()) && some.offers(.switches, in: SessionFilter()))
        // In the order of the list. The default one is that of the sessions that have none.
        #expect(some.values(of: .attention, in: SessionFilter()).map(\.value) == ["loud", "", "asleep"])
        let filter = changed(SessionFilter()) {
            $0.attention.include = ["Asleep", "later_on"]
            $0.switches.exclude = ["pinned"]
        }
        #expect(some.values(of: .attention, in: filter).last == FilterValue(value: "later_on", isGone: true))
        #expect(filter.choice(of: .attention, "asleep") == .only)
        // What the filter names can be let go of, whatever the collector has.
        #expect(values.offers(.attention, in: filter) && values.offers(.switches, in: filter))
        #expect(values.values(of: .switches, in: filter) == [FilterValue(value: "pinned", isGone: true)])
    }

    @Test func minutesAreAWholeNumber() {
        func minutes(_ typed: String) -> Duration? { HoursCount.minutes(typed, most: 60) }
        #expect(minutes("0") == .zero && minutes("7") == .seconds(420) && minutes("060") == .seconds(3600))
        for wrong in ["", "61", "-1", "+1", "1.5", " 1", "1 h", "\u{0661}", "99999999999999999999"] {
            #expect(minutes(wrong) == nil, "\(wrong)")
        }
    }
}
