import Board
import Foundation
import Meaning
import Testing
import UIKit
import UserNotifications

@testable import HighRaven

@MainActor
@Suite struct SystemNoticesTests {
    private let home = SampleBoard.home.fingerprint

    private func notice(_ session: String, _ kind: String = "needs_input") -> CollectorNotice {
        var notice = Notice(id: 1, kind: kind, sessionId: session)
        notice.title = "Fix the tray icon"
        notice.project = "example/shop"
        notice.question = "Should I merge it?"
        return CollectorNotice(collector: home, notice: notice)
    }

    @Test func aNoticeHasTheTextsOfTheDesktop() {
        let content = SystemNotices.content(of: notice("claude:1"))
        #expect(content.title == "shop")
        #expect(content.subtitle == "Fix the tray icon")
        #expect(content.body == "Needs input: Should I merge it?", "no picture says it")
        #expect(content.categoryIdentifier == "needs_input")
        #expect(content.badge == nil)
        // What waits for me and what a pull request needs are apart in the list of the system.
        let threads = ["needs_input", "stuck", "pr_blocked", "all_merged"].map {
            SystemNotices.content(of: notice("claude:1", $0)).threadIdentifier
        }
        #expect(threads == ["waits", "waits", "pulls", "pulls"])
        #expect(SystemNotices.content(of: notice("claude:1", "later")).categoryIdentifier == "other")
    }

    @Test func aNoticeHasThePictureOfItsProject() async throws {
        await PillIcons.shared.read()
        func drawn(_ kind: String, _ icon: String = "", of project: String = "example/shop") -> UIImage {
            var notice = Notice(id: 1, kind: kind, sessionId: "claude:1")
            notice.project = project
            var looks = PillLooks()
            looks.choose(ChosenLook(field: "project", value: "example/shop", look: PillLook(icon: icon)))
            return NoticePicture.draw(notice, looks: looks)
        }
        let kinds = NoticeText.kinds + ["later"]
        #expect(Set(kinds.map { drawn($0).pngData() }).count == kinds.count, "each has its own badge")
        #expect(drawn("error", "lucide:none").pngData() == drawn("error").pngData())
        #expect(drawn("error", "lucide:bird").pngData() != drawn("error").pngData())
        #expect(drawn("error", of: "").pngData() != drawn("error").pngData())

        let picture = try #require(SystemNotices.attachment(drawn("needs_input")))
        let content = SystemNotices.content(of: notice("claude:1"), picture)
        #expect(content.attachments == [picture])
        #expect(content.body == "Should I merge it?")
        try FileManager.default.removeItem(at: picture.url)
    }

    @Test func aTapOpensTheSessionOfItsNotification() {
        #expect(
            SystemNotices.target(of: SystemNotices.content(of: notice("claude:1")))
                == SessionTarget("claude:1", of: home))
        // One about no session, or with an ID that no session has, only opens the app.
        for id in ["", "claude:\n1", "..", String(repeating: "x", count: 501)] {
            #expect(SystemNotices.target(of: SystemNotices.content(of: notice(id))) == nil)
        }
        #expect(SystemNotices.notice(of: UNNotificationContent()) == nil)
        #expect(
            SystemNotices.notice(of: SystemNotices.content(of: notice("claude:1", "stuck")))
                == ShownNotice(collector: home, sessionId: "claude:1", kind: "stuck", noticeId: 1))
    }

    /// A locked screen that hides what is in a notification says at least this much.
    @Test func whatIsHiddenStillSaysItsKind() async {
        SystemNotices.shared.start()
        let categories = await UNUserNotificationCenter.current().notificationCategories()
        let words = Dictionary(
            uniqueKeysWithValues: categories.map { ($0.identifier, $0.hiddenPreviewsBodyPlaceholder) })
        #expect(words["needs_input"] == "Needs input")
        #expect(words["other"] == "News of a session")
        #expect(words["needs_approval"] == "Needs approval")
        #expect(words.count == NoticeText.kinds.count + 2)
        // Without this the title, which has that of the session, would show there.
        #expect(categories.allSatisfy { !$0.options.contains(.hiddenPreviewsShowTitle) })
        // Without this the system does not tell when the user clears one.
        #expect(categories.allSatisfy { $0.options.contains(.customDismissAction) })
    }

    @Test func leadsToTheQuestionOfTheSystemOnce() {
        let file = URL.temporaryDirectory.appending(path: "\(UUID().uuidString).json")
        defer { try? FileManager.default.removeItem(at: file) }
        func notices() -> Notices {
            Notices(
                board: SampleBoard(), collectors: CollectorList(file: file, tokens: Keychain()), file: file)
        }
        for permission in [NoticePermission.allowed, .refused, nil] { #expect(!notices().mayOffer(permission)) }
        #expect(notices().mayOffer(.canAsk))
        notices().setOffered()
        #expect(!notices().mayOffer(.canAsk))
    }

    @Test func theLicensesAreThere() {
        #expect(License.app.about() == "MIT License")
        #expect(License.icons.about() == "Lucide, Simple Icons and Lobe Icons")
        #expect(License.app.paragraphs().contains { $0.contains("Copyright (c) 2026 Rangel Reale") })
        #expect(License.icons.paragraphs().contains { $0.contains("Copyright (c) 2023 LobeHub") })
    }
}
