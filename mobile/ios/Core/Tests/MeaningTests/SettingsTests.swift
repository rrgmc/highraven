import Meaning
import TestSupport
import Testing

/// What is written back of a view's settings.
@Suite struct SettingsTests {
    private let defaultSwitches = json(
        """
        {"tasks": true, "summaries": true, "repositories": true, "pulls": true, "context": true, "times": true,
         "archived": false, "needs_input_first": false}
        """)

    @Test func whatIsNotKnownIsKept() {
        let stored = json(
            """
            {"filter": {"mood": {"include": ["calm"]}, "state": {"exclude": ["ended"]}, "max_age_seconds": 60},
             "group": ["project"], "order": "title", "reversed": true, "collapsed": ["project=shop"],
             "size": {"rows": 3, "of": [1.5, null, "x"]}}
            """)
        let settings = SessionListSettings(json: stored)
        #expect(settings.json == stored.merging(defaultSwitches) { $1 })

        // Also when what is known changes, or says nothing any more.
        let changedOne = changed(settings) {
            $0.filter = SessionFilter()
            $0.filter.project.include = ["shop"]
            $0.reversed = false
            $0.setCollapsed("project=shop", false)
            $0.context = false
        }
        #expect(
            changedOne.json
                == json(
                    """
                    {"filter": {"mood": {"include": ["calm"]}, "project": {"include": ["shop"]}}, "group": ["project"],
                     "order": "title", "size": {"rows": 3, "of": [1.5, null, "x"]}, "tasks": true, "summaries": true,
                     "repositories": true, "pulls": true, "context": false, "times": true, "archived": false,
                     "needs_input_first": false}
                    """))
    }

    /// Everything that the form can change, each alone, beside what is not known here. `title_below` and
    /// `dashboard_filter` are the desktop's.
    @Test func everySettingIsReadBackAsItWasWritten() {
        let changes: [(inout SessionListSettings) -> Void] =
            FilterField.allCases.flatMap { field in
                [Choice.only, .not].map { choice in { $0.filter.choose(field, "x", choice) } }
            } + GroupLevel.allCases.map { level in { $0.group = $0.group.with(level, at: 1) } }
            + SessionOrder.allCases.map { order in { $0.order = order } } + [
                { $0.filter.maxAge = .seconds(4 * 3600) }, { $0.filter = SessionFilter() }, { $0.group = [] },
                { $0.needsInputFirst.toggle() }, { $0.reversed.toggle() }, { $0.tasks.toggle() },
                { $0.summaries.toggle() }, { $0.repositories.toggle() }, { $0.pulls.toggle() },
                { $0.context.toggle() }, { $0.times.toggle() }, { $0.archived.toggle() },
                { $0.archivedChoice = .only },
                { $0.symbols.state = true }, { $0.symbols.state = false }, { $0.symbols.status = true },
                { $0.symbols.status = false }, { $0.layout = "calm" },
            ]
        for stored in [
            #"{"title_below": true, "dashboard_filter": false, "size": [1]}"#,
            #"{"title_below": false, "filter": {"mood": {"include": ["calm"]}, "state": {"exclude": ["ended"]}}}"#,
        ].map(json) {
            for (number, change) in changes.enumerated() {
                var views = SavedViews([SavedView(id: "a", name: "A", type: SavedView.sessions, settings: stored)])
                let wanted = changed(SessionListSettings(json: stored), change)
                views.change("a", change)
                views.change("gone", change)
                let settings = SavedViews(json: views.json).views[0].settings
                let read = SessionListSettings(json: settings)
                #expect(read.json == wanted.json, "\(number)")
                #expect((read.filter, read.group, read.order) == (wanted.filter, wanted.group, wanted.order))
                #expect(read.symbols == wanted.symbols && read.layout == wanted.layout)
                #expect(read.archivedChoice == wanted.archivedChoice)
                for key in ["title_below", "dashboard_filter", "size"] { #expect(settings[key] == stored[key]) }
                #expect(settings.object("filter")["mood"] == stored.object("filter")["mood"])
            }
        }
    }

    /// As the desktop writes it, so that an older version shows them with the others.
    @Test func onlyTheArchivedOnesIsAKeyBesideTheirs() {
        let both = SessionListSettings(json: json(#"{"archived": true, "archived_only": true, "size": 3}"#))
        #expect(both.archivedChoice == .only && both.json["archived_only"] == .bool(true))
        for choice in [Choice.any, .only, .not] {
            let written = changed(both) { $0.archivedChoice = choice }.json
            #expect(written["archived"] == .bool(choice != .not) && written["size"] == .integer(3))
            #expect(written["archived_only"] == (choice == .only ? .bool(true) : nil))
            #expect(SessionListSettings(json: written).archivedChoice == choice)
        }
        let alone = SessionListSettings(json: json(#"{"archived_only": true}"#))
        #expect(alone.archivedChoice == .not && alone.json["archived_only"] == nil, "alone it says nothing")
        #expect(SessionListSettings().archivedChoice == .not)
    }

    /// Folding a group must not take from the view what a newer version put there.
    @Test func groupsAndOrdersOfANewerVersionAreKeptUntilTheyAreChanged() {
        let stored = json(#"{"group": ["mood", "project"], "order": "luck"}"#)
        let settings = SessionListSettings(json: stored)
        #expect(settings.group == [.project] && settings.order == .lastActivity && settings.needsInputFirst)
        let folded = changed(settings) { $0.setCollapsed("project=a", true) }.json
        #expect(folded["group"] == stored["group"] && folded["order"] == stored["order"])
        let other = changed(settings) { ($0.group, $0.order) = ([.machine], .title) }.json
        #expect(other.texts("group") == ["machine"] && other.text("order") == "title")
    }

    /// "needs_input" was an order of its own once. Each view keeps the order that it had.
    @Test func theOldOrderIsASwitchNow() {
        func read(_ stored: String) -> SessionListSettings { SessionListSettings(json: json(stored)) }
        // A direction kept beside it did not count.
        for stored in ["{}", #"{"order": "needs_input"}"#, #"{"order": "needs_input", "reversed": true}"#] {
            let settings = read(stored)
            #expect(settings.needsInputFirst && settings.order == .lastActivity && !settings.isReversed)
        }
        let byTitle = read(#"{"order": "title", "reversed": true}"#)
        #expect(!byTitle.needsInputFirst && byTitle.order == .title && byTitle.isReversed)
        // Turned round now, it is no longer the old one.
        let turned = changed(read(#"{"order": "needs_input"}"#)) { $0.reversed = true }
        let again = SessionListSettings(json: turned.json)
        #expect(again.needsInputFirst && again.order == .lastActivity && again.isReversed)
        let off = SessionListSettings(json: changed(turned) { $0.needsInputFirst = false }.json)
        #expect(!off.needsInputFirst && off.order == .lastActivity && off.isReversed)
    }

    /// One saved before the pull requests had a switch keeps its look.
    @Test func thePullRequestsFollowTheRepositoriesUntilTheyAreSaid() {
        func pulls(_ stored: String) -> Bool { SessionListSettings(json: json(stored)).pulls }
        #expect(pulls("{}"))
        #expect(!pulls(#"{"repositories": false}"#))
        #expect(pulls(#"{"repositories": false, "pulls": true}"#))
    }

    /// The keys are those of the desktop, and none means as in the whole app.
    @Test func aViewSaysHowTheStateAndTheStatusShowOnlyWhereItDiffers() {
        let settings = SessionListSettings(json: json(#"{"state_as_circle": false, "status_as_square": "later"}"#))
        #expect(settings.symbols == SymbolChoice(state: false))
        #expect(settings.symbols.over(SymbolLook(state: true, status: true)) == SymbolLook(state: false, status: true))
        #expect(settings.json["state_as_circle"] == .bool(false))
        let other = changed(settings) { $0.symbols = SymbolChoice(status: true) }.json
        #expect(other["state_as_circle"] == nil)
        #expect(SessionListSettings(json: other).symbols == SymbolChoice(status: true))
    }

    @Test func aViewNamesItsLayoutOnlyWhenItHasOne() {
        func read(_ stored: String) -> SessionListSettings { SessionListSettings(json: json(stored)) }
        #expect(read("{}").layout.isEmpty && read("{}").json["layout"] == nil)
        let calm = read(#"{"layout": "calm"}"#)
        #expect(calm.layout == "calm" && changed(calm) { $0.tasks = false }.json["layout"] == .text("calm"))
        #expect(changed(calm) { $0.layout = "full" }.json["layout"] == .text("full"))
        #expect(changed(calm) { $0.layout = "" }.json["layout"] == nil)
        // Of a newer version, until another one is chosen.
        let newer = read(#"{"layout": {"of": 2}}"#)
        #expect(newer.layout.isEmpty && newer.json["layout"] == .object(["of": .integer(2)]))
        #expect(changed(newer) { $0.layout = "calm" }.json["layout"] == .text("calm"))
    }

    @Test func theSwitchForTheEndedOnesIsInTheFilterNow() {
        func settings(_ stored: String) -> SessionListSettings { SessionListSettings(json: json(stored)) }
        #expect(settings(#"{"ended": true}"#).filter.state.exclude.isEmpty)
        let hidden = settings(#"{"ended": false, "filter": {"state": {"exclude": ["idle"]}}}"#)
        #expect(hidden.filter.state.exclude == ["idle", "ended"])
        #expect(hidden.json["ended"] == nil)
        #expect(SessionListSettings(json: hidden.json).filter == hidden.filter)
        let both = settings(#"{"ended": false, "filter": {"state": {"exclude": ["ended"]}}}"#)
        #expect(both.filter.state.exclude == ["ended"])
    }

    @Test func anEmptyFilterIsLeftOut() {
        let settings = SessionListSettings(json: json(#"{"filter": {"state": {"include": ["idle"]}}}"#))
        #expect(changed(settings) { $0.filter = SessionFilter() }.json["filter"] == nil)
    }

    @Test func collapsedAndPinnedGroupsAreKeptOnceAndNotForEver() {
        var settings = SessionListSettings()
        settings.setPinned("project=a", true)
        for path in ["project=a", "project=b", "project=a"] { settings.setCollapsed(path, true) }
        #expect(settings.collapsed == ["project=b", "project=a"])
        settings.setCollapsed("project=b", false)
        settings.setPinned("project=a", false)
        #expect(settings.collapsed == ["project=a"] && settings.pinned.isEmpty)
        for number in 0..<300 { settings.setCollapsed("project=\(number)", true) }
        #expect(settings.collapsed.count == 200)
        #expect(settings.collapsed.last == "project=299")
        settings.collapse(all: ["project=x"])
        #expect(settings.collapsed == ["project=x"])
    }

    @Test func viewsOfAnotherTypeAreKept() {
        let stored = json(
            """
            {"version": 1, "chosen": "b", "views": [
              {"id": "a", "name": "By project", "type": "sessions", "settings": {"group": ["project"]}},
              {"id": "b", "name": "Weather", "type": "weather", "colour": "blue", "settings": {"days": [1, 2]}},
              {"id": "c", "name": "Odd", "type": "odd", "settings": [1]}
            ]}
            """)
        var views = SavedViews(json: stored)
        #expect(views.views.map(\.type) == ["sessions", "weather", "odd"])
        #expect(views.json == stored)

        views["b"]?.name = "Rain"
        #expect(
            views.json.objects("views")[1]
                == json(
                    """
                    {"id": "b", "name": "Rain", "type": "weather", "colour": "blue", "settings": {"days": [1, 2]}}
                    """))
        #expect(SessionListSettings(json: views.views[0].settings).group == [.project])
        #expect(SavedViews().json == json(#"{"version": 1, "views": []}"#))
    }

    private func views(_ names: String...) -> SavedViews {
        SavedViews(names.map { SavedView(id: $0.lowercased(), name: $0, type: SavedView.sessions) })
    }

    private func names(_ views: SavedViews) -> [String] { views.views.map(\.name) }

    @Test func viewsMoveOnlyWithinTheirRow() {
        func moved(_ id: String, by places: Int) -> [String] {
            names(changed(views("A", "B", "C")) { $0.move(id, by: places) })
        }
        #expect(moved("b", by: -1) == ["B", "A", "C"])
        #expect(moved("b", by: 1) == ["A", "C", "B"])
        #expect(moved("a", by: -1) == ["A", "B", "C"])
        #expect(moved("c", by: 1) == ["A", "B", "C"])
        #expect(moved("gone", by: 1) == ["A", "B", "C"])
    }

    @Test func aCopyStandsBesideItsViewWithAllThatItHas() {
        let stored = json(
            #"{"id": "a", "name": "Mine", "type": "weather", "colour": "blue", "settings": {"days": [1]}}"#)
        var views = SavedViews([SavedView(json: stored), SavedView(id: "b", name: "Other", type: SavedView.sessions)])
        views.duplicate("a", newId: "new")
        #expect(names(views) == ["Mine", "Mine 2", "Other"])
        #expect(views.views[1].json == stored.merging(json(#"{"id": "new", "name": "Mine 2"}"#)) { $1 })
        #expect(names(changed(views) { $0.duplicate("new", newId: "newer") })[2] == "Mine 3")
        #expect(changed(views) { $0.duplicate("gone", newId: "x") } == views)
    }

    @Test func viewsAreAddedAndDeletedButForTheLast() {
        var views = views("A")
        views.add(SavedView(id: "b", name: "B", type: SavedView.sessions))
        #expect(names(views) == ["A", "B"])
        #expect(views.freeName("A") == "A 2" && views.freeName("C") == "C")
        views.remove("a")
        #expect(names(views) == ["B"])
        views.remove("b")
        #expect(names(views) == ["B"])
    }

    @Test func aNameEndsInAtMostThreeDigitsOfItsOwn() {
        #expect(views("Week 12").freeName("Week 12") == "Week 2")
        #expect(views("Year 2026").freeName("Year 2026") == "Year 2026 2")
        #expect(views("A1").freeName("A1") == "A1 2")
    }
}
