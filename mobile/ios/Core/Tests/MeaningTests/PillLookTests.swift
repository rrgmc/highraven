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
        #expect(PillLook(shows: .text, text: "Lap").heading(for: "laptop") == "Lap")
        #expect(PillLook(shows: .icon, text: "Lap").heading(for: "laptop") == "laptop", "never an icon alone")
        #expect(PillField.project.shortName(of: "example/shop") == "shop")
        #expect(PillField.project.shortName(of: "shop") == "shop" && PillField.project.shortName(of: "") == "")
        #expect(PillField.machine.shortName(of: "example/shop") == "example/shop", "only a project has an account")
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

    @Test func readsAnImage() {
        // An orange disk on a teal tile.
        let sample =
            "iVBORw0KGgoAAAANSUhEUgAAAIAAAACAAgMAAAC+UIlYAAAACVBMVEUAAAAPdm75cxaVjRlxAAAAAXRSTlMAQObYZgAAATVJ"
            + "REFUeNrtmE0SgyAMhXHRI3Afj+BCXHAE7+MRWJhTtuMfoCGvFMd22r4t3yRhBpM8lZplDlKhtGHU+vObYdVsgEkIBPAhdApY"
            + "qqhMUrWcYc2h00Ar3mG9RyUBtVzCXAQEtAS0oMapSgRUMlBj4CYDzQmAloH2SwADlAtYIicBj/M9EQEdTRqSQD8DYwpYAsQh"
            + "1DFAHCIEaBMPdB4YWMB6wLEAEZdDcRnCHBmADQHHAH0IjAxAxFap2BKCIp4HbAy4fKCPgTEfIOLveR7Q7YHhesDuAfcH3gV8"
            + "wnu44Nmf8G2W94fyHgXbIG6ksBWXd3s4UPBIgkMNjkU8WOFohsMdrwdwwcAryktb0I+sixcs3uXuoNyhYBNU7rOglYNmENtJ"
            + "aEihpYWmGNtqaMyxtYc/B6TfC3csFTxBPPRkhwAAAABJRU5ErkJggg=="
        let id = "image:1c85ebe09688381734e6e621487ea5a0"
        func looks(_ icon: String, _ image: String) -> PillLooks {
            PillLooks(json: [
                "looks": .list([
                    .object([
                        "field": .text("project"), "value": .text("example/shop"), "icon": .text(icon),
                        "image": .text(image),
                    ])
                ])
            ])
        }
        let read = looks(id, sample)
        #expect(read.look(of: "project", "example/shop") == PillLook(icon: id))
        #expect(read.image(of: id)?.png.count == 400)
        #expect(PillLooks(json: read.json) == read, "the last copy has it")
        #expect(PillImage.isID(id))
        // The collector knows it by its ID.
        #expect(ChosenLook(field: "project", value: "example/shop", look: PillLook(icon: id)).json["image"] == nil)
        // Changing another look keeps it.
        var other = read
        other.choose(ChosenLook(field: "machine", value: "laptop", look: PillLook(icon: "lucide:laptop")))
        #expect(other.image(of: id) == read.image(of: id))

        #expect(read.image(of: "") == nil)
        let wrong = "image:" + String(repeating: "0", count: 32)
        #expect(looks(wrong, sample).image(of: wrong) == nil, "another image than the ID says")
        #expect(looks(wrong, sample).look(of: "project", "example/shop") == PillLook(icon: wrong), "kept without it")
        for text in ["", "no base64!", "R0lGODlhAQABAAAAACw=", String(sample.prefix(40))] {
            #expect(looks(id, text).image(of: id) == nil, "\(text)")
        }
        #expect(looks("lucide:laptop", sample).image(of: "lucide:laptop") == nil, "of the icon set")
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
        form.text = String(repeating: "a", count: 64)
        form.text += "b"
        #expect(form.text == String(repeating: "a", count: 64))
        form.text = String(repeating: "👩‍💻", count: 22)
        #expect(form.text.unicodeScalars.count == 64)
        #expect(form.chosen.look.text.unicodeScalars.count <= 64)
    }
}
