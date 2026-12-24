import Meaning
import TestSupport
import Testing

@Suite struct PillLookTests {
    @Test func whatAPillSays() {
        #expect(PillLook().label(for: "laptop") == "laptop")
        #expect(PillLook(shows: .text, text: "Lap").label(for: "laptop") == "Lap")
        #expect(PillLook(shows: .text).label(for: "laptop") == "laptop", "a short text that says nothing")
        #expect(PillLook(shows: .icon, text: "Lap").label(for: "laptop") == "")
        #expect(PillLook(text: "Lap").isPlain)
        #expect(!PillLook(icon: "lucide:laptop").isPlain)
    }

    @Test func readsWhatACollectorSends() {
        let looks = PillLooks(
            json: json(
                """
                {"looks": [
                  {"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "text", "text": " Lap "},
                  {"field": "project", "value": "example/shop", "shows": "icon"},
                  {"field": "account", "value": "work", "icon": "later:thing", "shows": "in a later version"},
                  {"field": "account", "value": "plain", "shows": "name"},
                  {"field": "machine", "icon": "lucide:laptop"}, 5
                ]}
                """))
        #expect(looks.look(of: "machine", "laptop") == PillLook(icon: "lucide:laptop", shows: .text, text: "Lap"))
        #expect(looks.look(of: "project", "example/shop") == PillLook(shows: .icon))
        #expect(looks.look(of: "account", "work") == PillLook(icon: "later:thing"), "an unknown icon is kept")
        #expect(looks.look(of: "account", "laptop") == PillLook(), "another field")
        #expect(looks.json.objects("looks").count == 3)
        #expect(PillLooks(json: looks.json) == looks)
        #expect(PillLooks(json: json(#"{"looks": "none"}"#)) == PillLooks())
    }

    @Test func aPlainLookTakesItAway() {
        let chosen = ChosenLook(field: "machine", value: "laptop", look: PillLook(icon: "lucide:laptop"))
        #expect(
            chosen.json == json(#"{"field": "machine", "value": "laptop", "shows": "name", "icon": "lucide:laptop"}"#))
        var looks = PillLooks()
        looks.choose(chosen)
        #expect(looks.look(of: "machine", "laptop") == chosen.look)
        looks.choose(changed(chosen) { $0.look = PillLook() })
        #expect(looks == PillLooks())
    }

    @Test func aSessionHasThePillsThatItHasNamesFor() {
        var session = Session(id: "claude:1")
        #expect(session.pillOwners.isEmpty)
        session.project = "example/shop"
        session.machine = "laptop"
        #expect(session.pillOwners == [PillOwner(.project, "example/shop"), PillOwner(.machine, "laptop")])
        session.account = "work"
        #expect(
            session.pillOwners == [
                PillOwner(.project, "example/shop"), PillOwner(.account, "work"), PillOwner(.machine, "laptop"),
            ])
        // In the order of a row.
        session.agent = "claude"
        #expect(session.pillOwners.map(\.field) == [.project, .account, .agent, .machine])
    }

    @Test func theFormHasEveryChoice() {
        let owner = PillOwner(.machine, "laptop")
        var form = PillForm(owner, PillLook())
        #expect(form.chosen == ChosenLook(field: "machine", value: "laptop", look: PillLook()))
        form.icon = "lucide:laptop"
        form.shows = .icon
        #expect(form.isComplete)
        #expect(form.chosen.look == PillLook(icon: "lucide:laptop", shows: .icon))
        form.shows = .text
        #expect(!form.isComplete, "a short text that says nothing")
        form.text = "  "
        #expect(!form.isComplete)
        form.text = " Lap "
        #expect(form.isComplete)
        #expect(form.chosen.look == PillLook(icon: "lucide:laptop", shows: .text, text: "Lap"))
        // What was typed stays while another choice is tried.
        form.shows = .name
        #expect(form.chosen.look.text == "Lap")
        form.icon = ""
        #expect(form.chosen.look.isPlain)
        #expect(PillForm(owner, PillLook(icon: "later:thing", shows: .icon)).chosen.look.icon == "later:thing")
    }

    /// The limit is the collector's, which counts the characters of Unicode.
    @Test func theFormTakesNoLongerText() {
        var form = PillForm(PillOwner(.machine, "laptop"), PillLook(shows: .text))
        form.text = String(repeating: "a", count: 24)
        form.text += "b"
        #expect(form.text == String(repeating: "a", count: 24))
        form.text = String(repeating: "👩‍💻", count: 9)
        #expect(form.text.unicodeScalars.count == 24)
        #expect(form.chosen.look.text.unicodeScalars.count <= 24)
    }
}
