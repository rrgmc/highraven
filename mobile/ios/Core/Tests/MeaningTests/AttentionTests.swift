import TestSupport
import Testing

@testable import Meaning

/// The levels and the switches, beside the shared cases of `tests/cases/attention`. Their names are mostly
/// those that no version knows, as all of them come from the collector.
@Suite struct AttentionTests {
    private let choices = AttentionChoices(
        json: json(
            """
            {"levels": [{"id": "loud", "name": "Loud", "about": "Tells of all.", "icon": "lucide:bell-ring"},
                        {"id": "usual", "name": "Usual", "icon": "lucide:bell", "default": true},
                        {"id": "asleep", "name": "Asleep", "about": "Tells of nothing.", "icon": "lucide:later"},
                        {"name": "Nobody can ask for it"}, {"id": "loud", "name": "Again"}, 7],
             "switches": [{"id": "starred", "name": "Starred", "icon": "lucide:star"}, {"id": "", "name": "None"}],
             "later": true}
            """))

    private func session(_ text: String) -> Session { Session(json: json(text)) }

    @Test func readsWhatThereIsToChooseFrom() {
        #expect(choices.levels.map(\.name) == ["Loud", "Usual", "Asleep"])
        #expect(choices.switches.map(\.name) == ["Starred"])
        #expect(choices.level("")?.name == "Usual")
        #expect(choices.level("asleep")?.about == "Tells of nothing.")
        #expect(choices.level("later_on") == nil && choices.theSwitch("later_on") == nil)
        #expect(AttentionChoices(json: choices.json) == choices)
        #expect(AttentionChoices(json: [:]).isEmpty && !choices.isEmpty)
    }

    @Test func theNamesAreTheCollectors() {
        #expect(Texts.level(choices, "") == "Usual" && Texts.level(choices, "asleep") == "Asleep")
        #expect(Texts.level(choices, "later_on") == "Later on")
        #expect(Texts.level(AttentionChoices(), "") == "(no level)")
        #expect(Texts.switchName(choices, "starred") == "Starred")
        #expect(Texts.switchName(choices, "for_the_team") == "For the team")
    }

    @Test func aSessionKeepsWhatIsNotKnownHere() {
        let one = session(
            """
            {"id": "claude:1", "state": "error", "status": {"kind": "needs_you"},
             "attention": {"level": "later_on", "note": "Waits", "since": "2026-12-01T12:00:00Z", "counts": true},
             "switches": ["starred", "for_the_team", "starred"]}
            """)
        #expect(one.level == "later_on" && one.attention?.note == "Waits")
        #expect(one.attention?.since == time("2026-12-01T12:00:00Z"))
        #expect(one.switches == ["starred", "for_the_team"], "each once")
        #expect(one.dependsOnMe && !one.isLeftOut)
        #expect(Session(json: one.json) == one)
    }

    /// From a collector that is too old, or in a copy that an older app has kept.
    @Test func aSessionWithoutThemIsAsBefore() {
        let one = session(#"{"id": "claude:1", "state": "error", "status": {"kind": "needs_you"}}"#)
        #expect(one.attention == nil && one.level == "" && one.switches.isEmpty)
        #expect(one.dependsOnMe && !one.isLeftOut && !one.isApart)
        #expect(one.json["attention"] == nil && one.json["switches"] == nil)
        #expect(session(#"{"id": "claude:1", "attention": "loud", "switches": "starred"}"#).attention == nil)
    }

    /// What it means comes from the collector, whatever the level is called.
    @Test func onlyTheAnswersOfTheCollectorCount() {
        func one(counts: Bool, dimmed: Bool) -> Session {
            changed(Session(id: "claude:1")) {
                ($0.state, $0.isStuck) = (.needsInput, true)
                $0.status = SessionStatus(.needsYou)
                $0.attention = SessionAttention(level: "later_on", counts: counts, isDimmed: dimmed)
            }
        }
        #expect(one(counts: true, dimmed: true).dependsOnMe && !one(counts: true, dimmed: true).isApart)
        #expect(!one(counts: false, dimmed: false).dependsOnMe && !one(counts: false, dimmed: false).isApart)
        #expect(!one(counts: false, dimmed: true).canBeSetAside && one(counts: false, dimmed: true).isApart)
    }

    @Test func aGroupHasTheIconOfItsLevel() {
        let sessions = ["loud", "asleep", "later_on"].map { level in
            changed(Session(id: level)) {
                $0.attention = SessionAttention(level: level, isDimmed: level == "asleep")
            }
        }
        func icons(_ group: GroupLevel) -> [String] {
            let settings = changed(SessionListSettings()) { $0.group = [group] }
            let list = SessionList(
                sessions, categories: Categories(), attention: choices, settings: settings,
                now: Instant(milliseconds: 0))
            return list.rows.compactMap { if case .group(let row) = $0 { row.icon } else { nil } }
        }
        #expect(icons(.attention) == ["lucide:bell-ring", "lucide:later", ""])
        #expect(icons(.status) == ["lucide:later", ""])
        #expect(icons(.agent) == [""])
    }

    @Test func aNoteIsOneLineOfAtMost200Characters() {
        #expect(SessionAttention.note(of: "  waits for\n the\tteam ") == "waits for the team")
        #expect(SessionAttention.note(of: " \n") == "")
        let long = String(repeating: "é", count: 200)
        #expect(SessionAttention.fitting(long) == long)
        #expect(SessionAttention.fitting(long + "x") == long)
        #expect(SessionAttention.note(of: long + " and more") == long)
        // The last one is several characters of Unicode, and never cut in two.
        let family = "\u{1F468}\u{200D}\u{1F469}\u{200D}\u{1F467}"
        #expect(SessionAttention.fitting(String(repeating: "x", count: 197) + family).count == 197)
        #expect(SessionAttention.fitting(String(repeating: "x", count: 195) + family).hasSuffix(family))
    }

    /// Those of the desktop.
    @Test func aViewKeepsItsFilterAndItsGroups() {
        let stored = json(
            """
            {"filter": {"attention": {"include": ["", "later_on"]}, "switches": {"exclude": ["starred"]}},
             "group": ["attention", "project"]}
            """)
        let settings = SessionListSettings(json: stored)
        #expect(settings.filter.attention.include == ["", "later_on"])
        #expect(settings.filter.switches.exclude == ["starred"])
        #expect(settings.group == [.attention, .project])
        let again = SessionListSettings(json: settings.json)
        #expect(again.filter == settings.filter && again.group == settings.group)
        // One from before there were any.
        let older = SessionListSettings(json: json(#"{"filter": {"state": {"exclude": ["ended"]}}, "group": []}"#))
        #expect(older.filter.attention == SessionFilter.Field() && older.filter.switches == SessionFilter.Field())
        #expect(older.filter.state.exclude == ["ended"] && older.group.isEmpty)
    }
}
