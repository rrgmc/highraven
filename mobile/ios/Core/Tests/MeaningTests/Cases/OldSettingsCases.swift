import TestSupport
import Testing

@testable import Meaning

@Suite struct OldSettingsCases: CasesSuite {
    static let file = "old_settings.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["settings"]) }

    private func view(_ one: SharedCase) -> SavedView {
        SavedView(json: ["id": .text("a"), "type": .text(SavedView.sessions), "settings": .object(one.input.object("settings"))])
    }

    @Test(arguments: try cases())
    func aViewIsReadWithOneStatus(_ one: SharedCase) { one.expect(.object(view(one).settings)) }

    /// What is written is no longer the old form.
    @Test(arguments: try cases())
    func aViewIsWrittenWithOneStatus(_ one: SharedCase) { one.expect(.object(view(one).json.object("settings"))) }
}

/// docs/design.md, "Settings of earlier versions".
@Suite struct OldLayoutTests {
    @Test(arguments: SessionLook.Mark.allCases)
    func aStateThatWasChosenSinceThenDoesNotComeBack(_ mark: SessionLook.Mark) {
        let stored: JSONObject = ["state": .text("symbol"), "status": .text("symbol"), "later": .integer(5)]
        var look = SessionLook(json: stored)
        #expect(look.status == .symbol)
        look.status = mark
        let written = look.json(over: stored)
        #expect(written["state"] == nil)
        #expect(written["later"] == .integer(5))
        #expect(SessionLook(json: written).status == mark)
    }
}
