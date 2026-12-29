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
