import TestSupport
import Testing

@testable import Meaning

@Suite struct NoticeCases: CasesSuite {
    static let file = "notice.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["notice", "shows_status"]) }

    @Test(arguments: try cases())
    func saysWhatItIsAbout(_ one: SharedCase) {
        let notice = Notice(json: one.input.object("notice"))
        let lines = NoticeText.lines(notice, showsStatus: one.input.flag("shows_status"))
        var said: JSONObject = [
            "title": .text(lines.title), "subtitle": .text(lines.subtitle), "text": .text(lines.text),
        ]
        if !notice.project.isEmpty {
            said["initials"] = .text(ProjectSign.initials(of: notice.project))
            said["color"] = .text(ProjectSign.color(of: notice.project))
        }
        one.expect(.object(said))
    }
}
