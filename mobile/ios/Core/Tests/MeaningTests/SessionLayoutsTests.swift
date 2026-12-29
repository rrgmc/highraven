import Meaning
import TestSupport
import Testing

/// How the set of layouts is changed, and what is written back of it.
@Suite struct SessionLayoutsTests {
    private let noSummary = changed(SessionLook()) { $0.summary = false }
    private let noAge = changed(SessionLook()) { $0.lastActivity = false }

    private func names(_ layouts: SessionLayouts) -> [String] { layouts.own.map(\.name) }

    @Test func theBuiltInOnesKeepTheirNamesAndStay() {
        let layouts = SessionLayouts()
        #expect(layouts.all.map(\.id) == ["full", "compact", "calm", "pull_requests"])
        #expect(Set(layouts.all.map(\.look)).count == 4)
        for id in layouts.all.map(\.id) {
            let same = changed(layouts) {
                $0.rename(id, "Mine")
                $0.remove(id)
                $0.reset(id)
            }
            #expect(same == layouts)
        }
        #expect(layouts.standard.look == SessionLook())
        #expect(
            layouts.json
                == json(
                    """
                    {"version": 1, "default": "full", "layouts": [],
                     "rows": {"highlight": "off", "spacing": "tight", "stripes": false, "edges": true}}
                    """))
    }

    /// Else the old state would win over the choice at the next start.
    @Test func theOldStateIsNotWrittenBack() {
        let old = json(#"{"state": "label", "status": "symbol"}"#)
        let circle = changed(SessionLook(json: old)) { $0.status = .symbol }
        let written = circle.json(over: old)
        #expect(written["state"] == nil && SessionLook(json: written) == circle)
    }

    @Test func theRowsAreOfNoLayout() {
        let striped = changed(RowsLook()) { $0.stripes = true }
        var layouts = SessionLayouts()
        layouts.rows = striped
        #expect(layouts.all == SessionLayouts().all && !layouts.isChanged("full"))
        layouts.add("a", name: "Mine", look: noSummary)
        layouts.remove("a")
        layouts.reset("full")
        #expect(layouts.rows == striped && SessionLayouts(json: layouts.json).rows == striped)
        // A file from before they were there, or with something else in their place.
        for text in ["{}", #"{"rows": 3}"#, #"{"rows": {}}"#] {
            #expect(SessionLayouts(json: json(text)).rows == RowsLook(), "\(text)")
        }
    }

    @Test func aBuiltInOneIsChangedAndReset() throws {
        let came = SessionLayouts()
        let ids = ["full", "compact", "calm", "pull_requests"]
        let layouts = changed(came) { $0.setLook("calm", noSummary) }
        #expect(layouts.all.map(\.id) == ids && ids.filter(layouts.isChanged) == ["calm"])
        let calm = try #require(layouts["calm"])
        #expect(calm.look == noSummary && calm.name == "Calm" && calm.isBuiltIn && layouts.own.isEmpty)
        // It alone is written, as the others follow the version.
        #expect(layouts.json.objects("layouts").map { $0.text("id") } == ["calm"])
        let read = SessionLayouts(json: layouts.json)
        #expect(read.all.map(\.look) == layouts.all.map(\.look) && read.all.map(\.name) == layouts.all.map(\.name))
        #expect(read.json == layouts.json)
        // As it came, by itself or by hand.
        #expect(changed(layouts) { $0.reset("calm") } == came)
        let look = try #require(came["calm"]).look
        #expect(changed(layouts) { $0.setLook("calm", look) } == came)
        // A copy has the change, and stays.
        let copied = changed(layouts) {
            $0.duplicate("calm", newId: "b")
            $0.reset("calm")
        }
        #expect(names(copied) == ["Calm 2"] && copied["b"]?.look == noSummary && !copied.isChanged("b"))
        // Full is still what a view gets whose layout is gone.
        #expect(changed(came) { $0.setLook("full", noSummary) }.used("gone").look == noSummary)
    }

    @Test func eachNameIsThereOnce() {
        var layouts = SessionLayouts()
        layouts.add("a", name: "  Quiet\n one ", look: noSummary)
        layouts.duplicate("a", newId: "b")
        layouts.duplicate("full", newId: "c")
        layouts.add("d", name: " ", look: noSummary)
        #expect(names(layouts) == ["Quiet one", "Quiet one 2", "Full 2", "Layout"])
        #expect(layouts.own.allSatisfy { !$0.isBuiltIn })
        #expect(names(changed(layouts) { $0.duplicate("b", newId: "e") }).last == "Quiet one 3")
        #expect(changed(layouts) { $0.duplicate("gone", newId: "e") } == layouts)
        #expect(changed(layouts) { $0.rename("b", "Calm") }["b"]?.name == "Calm 2")
        for (id, name) in [("b", "Quiet one"), ("b", " "), ("b", "Quiet one 2"), ("gone", "Other")] {
            #expect(changed(layouts) { $0.rename(id, name) } == layouts)
        }
    }

    @Test func aCopyChangesAlone() {
        var layouts = SessionLayouts()
        layouts.add("a", name: "Mine", look: noSummary)
        layouts.duplicate("a", newId: "b")
        layouts.setLook("b", noAge)
        #expect(layouts.own.map(\.look) == [noSummary, noAge])
    }

    @Test func aViewWithoutALayoutFollowsTheDefault() {
        var layouts = SessionLayouts()
        layouts.add("a", name: "Mine", look: noSummary)
        #expect(["", "gone", "a", "calm"].map { layouts.used($0).id } == ["full", "full", "a", "calm"])
        #expect(changed(layouts) { $0.setDefault("gone") } == layouts)
        layouts.setDefault("a")
        #expect(["", "gone", "calm"].map { layouts.used($0).id } == ["a", "a", "calm"])
        layouts.add("b", name: "Other", look: noSummary)
        layouts.remove("b")
        #expect(layouts.defaultId == "a")
        #expect(changed(layouts) { $0.remove("a") } == SessionLayouts())
        let calm = changed(layouts) {
            $0.setDefault("calm")
            $0.remove("a")
        }
        #expect(calm.defaultId == "calm")
    }

    @Test func theViewsThatFollowTheDefaultCountForIt() {
        var layouts = SessionLayouts()
        layouts.add("a", name: "Mine", look: noSummary)
        func view(_ layout: String?, _ type: String = SavedView.sessions) -> SavedView {
            SavedView(id: layout ?? "none", name: "", type: type, settings: layout.map { ["layout": .text($0)] } ?? [:])
        }
        let views = SavedViews([view(nil), view("gone"), view("a"), view("full"), view("a", SavedView.activity)])
        func counts(_ layouts: SessionLayouts) -> [Int] {
            ["full", "calm", "a"].map { layouts.count(of: views, using: $0) }
        }
        #expect(counts(layouts) == [3, 0, 1])
        layouts.setDefault("a")
        #expect(counts(layouts) == [1, 0, 3])
        #expect(["a", "calm", "gone", ""].map(layouts.chosen) == ["a", "calm", "", ""])
    }

    @Test func whatIsNotKnownIsKept() throws {
        let stored = json(
            """
            {"version": 1, "default": "loud", "later": 2,
             "rows": {"highlight": "glows", "spacing": "wide", "stripes": false, "edges": true, "font": "large"}, "layouts": [
              {"id": "a", "name": "Mine", "later": [1], "choices": {"title": "below", "pulls": "mine", "summary": false}}]}
            """)
        func others(_ json: JSONObject) -> JSONObject { changed(json) { $0["layouts"] = nil } }
        var layouts = SessionLayouts(json: stored)
        #expect(layouts.standard.id == "full" && layouts["a"]?.look == noSummary)
        #expect(others(layouts.json) == others(stored))
        // And so does a copy.
        #expect(changed(layouts) { $0.duplicate("a", newId: "b") }["b"]?.choices["pulls"] == .text("mine"))

        layouts.rename("a", "Other")
        layouts.setLook("a", SessionLook())
        #expect(others(layouts.json) == others(stored))
        let one = try #require(layouts.json.objects("layouts").first)
        #expect(one["later"] == .list([.integer(1)]) && one.text("name") == "Other")
        #expect(
            one.object("choices") == SessionLook().json.merging(json(#"{"title": "below", "pulls": "mine"}"#)) { $1 })
        #expect(SessionLayouts(json: layouts.json).json == layouts.json)

        #expect(layouts.rows == changed(RowsLook()) { $0.spacing = .wide })
        layouts.rows.stripes = true
        #expect(
            layouts.json.object("rows")
                == json(#"{"highlight": "glows", "spacing": "wide", "stripes": true, "edges": true, "font": "large"}"#))
    }

    @Test func aFileCanHaveWhatCannotBeUsed() {
        let layouts = SessionLayouts(
            json: json(
                """
                {"layouts": [{"name": "No ID"}, 3, {"id": "full", "name": "Mine"}, {"id": "a", "name": "Calm"},
                  {"id": "a", "name": "Again"}, {"id": "b"}]}
                """))
        #expect(layouts.own.map(\.id) == ["a", "b"] && names(layouts) == ["Calm 2", "Layout"])
        #expect(layouts.defaultId == "full")
    }
}
