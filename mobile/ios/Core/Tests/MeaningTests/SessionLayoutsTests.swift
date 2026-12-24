import Meaning
import TestSupport
import Testing

/// How the set of layouts is changed, and what is written back of it.
@Suite struct SessionLayoutsTests {
    private let noSummary = changed(SessionLook()) { $0.summary = false }
    private let striped = changed(SessionLook()) { $0.stripes = true }

    private func names(_ layouts: SessionLayouts) -> [String] { layouts.own.map(\.name) }

    @Test func theBuiltInOnesCannotBeChanged() {
        let layouts = SessionLayouts()
        #expect(layouts.all.map(\.id) == ["full", "compact", "calm", "pull_requests"])
        #expect(Set(layouts.all.map(\.look)).count == 4)
        for id in layouts.all.map(\.id) {
            let same = changed(layouts) {
                $0.rename(id, "Mine")
                $0.setLook(id, striped)
                $0.remove(id)
            }
            #expect(same == layouts)
        }
        #expect(layouts.standard.look == SessionLook())
        #expect(layouts.json == json(#"{"version": 1, "default": "full", "layouts": []}"#))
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
        layouts.setLook("b", striped)
        #expect(layouts.own.map(\.look) == [noSummary, striped])
        #expect(layouts.first(with: noSummary)?.id == "a" && layouts.first(with: striped)?.id == "b")
        #expect(layouts.first(with: SessionLook())?.id == "full")
        #expect(layouts.first(with: changed(SessionLook()) { $0.lastActivity = false }) == nil)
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
            {"version": 1, "default": "loud", "converted": true, "later": 2, "layouts": [
              {"id": "a", "name": "Mine", "later": [1], "choices": {"title": "below", "pulls": "mine", "summary": false}}]}
            """)
        func others(_ json: JSONObject) -> JSONObject { changed(json) { $0["layouts"] = nil } }
        var layouts = SessionLayouts(json: stored)
        #expect(layouts.isConverted && layouts.standard.id == "full" && layouts["a"]?.look == noSummary)
        // It looks otherwise in a newer version, so another view does not get it.
        #expect(layouts.first(with: noSummary) == nil)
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
    }

    @Test func aFileCanHaveWhatCannotBeUsed() {
        var layouts = SessionLayouts(
            json: json(
                """
                {"layouts": [{"name": "No ID"}, 3, {"id": "full", "name": "Mine"}, {"id": "a", "name": "Calm"},
                  {"id": "a", "name": "Again"}, {"id": "b"}]}
                """))
        #expect(layouts.own.map(\.id) == ["a", "b"] && names(layouts) == ["Calm 2", "Layout"])
        #expect(layouts.defaultId == "full" && !layouts.isConverted)
        layouts.isConverted = true
        #expect(SessionLayouts(json: layouts.json).isConverted)
    }
}
