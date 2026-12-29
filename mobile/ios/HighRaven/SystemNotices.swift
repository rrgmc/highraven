import Board
import Foundation
import Meaning
import UIKit
import UserNotifications

/// The notifications as iOS has them, and the taps on them.
@MainActor
final class SystemNotices: NSObject, NoticeSystem {
    /// There is one, as the system has one place for the app's notifications.
    static let shared = SystemNotices()

    private nonisolated static let collector = "collector"
    private nonisolated static let session = "session"
    private nonisolated static let kind = "kind"
    private nonisolated static let noticeId = "notice"
    /// Of a kind that this version does not know.
    private nonisolated static let otherKind = "other"
    /// Of "needs_input", with words of its own.
    private nonisolated static let approvalKind = "needs_approval"

    /// Opens a session after a tap. A tap that started the app waits for it.
    var onTap: ((SessionTarget) -> Void)? {
        didSet {
            guard let onTap, let waiting else { return }
            self.waiting = nil
            onTap(waiting)
        }
    }

    /// Those of the app that shows. Clearing a notification can start the app without its screens.
    weak var collectors: CollectorList?

    /// The looks of the collector that the app shows.
    var looks: () -> PillLooks = { PillLooks() }

    private var waiting: SessionTarget?
    private var center: UNUserNotificationCenter { .current() }

    /// Before the app has started, or the system does not tell of the tap that started it.
    func start() {
        center.delegate = self
        center.setNotificationCategories(Self.categories)
    }

    func permission() async -> NoticePermission {
        switch await center.notificationSettings().authorizationStatus {
        case .notDetermined: .canAsk
        case .denied: .refused
        default: .allowed
        }
    }

    /// The system's question. It answers at once when it was asked before.
    func ask() async {
        _ = try? await center.requestAuthorization(options: [.alert, .sound])
    }

    // What the desk needs.

    func show(_ notice: CollectorNotice) async {
        await PillIcons.shared.read()
        let picture = Self.attachment(NoticePicture.draw(notice.notice, looks: looks()))
        let request = UNNotificationRequest(
            identifier: ShownNotice(notice).id, content: Self.content(of: notice, picture), trigger: nil)
        // Without the permission the system refuses it.
        try? await center.add(request)
    }

    func shown() async -> [ShownNotice] {
        await center.deliveredNotifications().compactMap { Self.notice(of: $0.request.content) }
    }

    func takeBack(_ ids: [String]) { center.removeDeliveredNotifications(withIdentifiers: ids) }

    // What a notification has in it.

    /// Where the system hides what is in a notification, as on a locked screen, it shows only these words.
    private static var categories: Set<UNNotificationCategory> {
        func category(_ id: String, _ words: String) -> UNNotificationCategory {
            // With the option the system tells when the user clears one.
            UNNotificationCategory(
                identifier: id, actions: [], intentIdentifiers: [], hiddenPreviewsBodyPlaceholder: words,
                options: .customDismissAction)
        }
        return Set(NoticeText.kinds.map { category($0, NoticeText.heading(kind: $0)) })
            .union([
                category(approvalKind, NoticeText.heading(kind: "needs_input", reason: Needs.approvalReason)),
                category(otherKind, "News of a session"),
            ])
    }

    /// The system takes the file away. Nil when it could not be written.
    static func attachment(_ picture: UIImage) -> UNNotificationAttachment? {
        let file = URL.temporaryDirectory.appending(path: "notice-\(UUID().uuidString).png")
        guard let png = picture.pngData(), (try? png.write(to: file)) != nil else { return nil }
        if let attachment = try? UNNotificationAttachment(identifier: "project", url: file) { return attachment }
        try? FileManager.default.removeItem(at: file)
        return nil
    }

    static func content(of notice: CollectorNotice, _ picture: UNNotificationAttachment? = nil)
        -> UNNotificationContent
    {
        let about = notice.notice
        let lines = NoticeText.lines(about, showsStatus: picture != nil)
        let content = UNMutableNotificationContent()
        content.title = lines.title
        content.subtitle = lines.subtitle
        content.body = lines.text
        content.attachments = picture.map { [$0] } ?? []
        content.sound = .default
        content.categoryIdentifier =
            about.kind == "needs_input" && about.reason == Needs.approvalReason
            ? approvalKind : NoticeText.kinds.contains(about.kind) ? about.kind : otherKind
        // The system puts those of one kind together.
        content.threadIdentifier = isAboutPulls(about.kind) ? "pulls" : "waits"
        content.userInfo = [
            collector: notice.collector.text, session: about.sessionId, kind: about.kind, noticeId: about.id,
        ]
        return content
    }

    nonisolated static func notice(of content: UNNotificationContent) -> ShownNotice? {
        func text(_ key: String) -> String? { content.userInfo[key] as? String }
        guard let collector = text(collector).flatMap(Fingerprint.init(text:)), let session = text(session),
            let kind = text(kind), let id = content.userInfo[noticeId] as? Int
        else { return nil }
        return ShownNotice(collector: collector, sessionId: session, kind: kind, noticeId: id)
    }

    /// Nil for one that is about no session: the app just opens.
    nonisolated static func target(of content: UNNotificationContent) -> SessionTarget? {
        guard let notice = notice(of: content), isSessionId(notice.sessionId) else { return nil }
        return SessionTarget(notice.sessionId, of: notice.collector)
    }

    private func tapped(_ target: SessionTarget) {
        if let onTap { onTap(target) } else { waiting = target }
    }

    private func cleared(_ notice: ShownNotice) {
        let collectors = self.collectors ?? .stored()
        UIApplication.shared.finish { await collectors.tellCleared(notice.noticeId, of: notice.collector) }
    }
}

extension SystemNotices: UNUserNotificationCenterDelegate {
    /// While the app is open the system shows nothing by itself. It wants the answer on the thread that it asks
    /// on, which the `async` form of this does not give: iPadOS 17 then shows no banner.
    nonisolated func userNotificationCenter(
        _ center: UNUserNotificationCenter, willPresent notification: UNNotification,
        withCompletionHandler done: @escaping (UNNotificationPresentationOptions) -> Void
    ) {
        done([.banner, .list, .sound])
    }

    /// The system takes the notification away.
    nonisolated func userNotificationCenter(
        _ center: UNUserNotificationCenter, didReceive response: UNNotificationResponse,
        withCompletionHandler done: @escaping () -> Void
    ) {
        let content = response.notification.request.content
        switch response.actionIdentifier {
        case UNNotificationDefaultActionIdentifier:
            if let target = Self.target(of: content) { Task { @MainActor in self.tapped(target) } }
        case UNNotificationDismissActionIdentifier:
            if let notice = Self.notice(of: content) {
                // The system stops the app after its answer, so what is to go on begins before it.
                nonisolated(unsafe) let done = done
                Task { @MainActor in
                    self.cleared(notice)
                    done()
                }
                return
            }
        default: break
        }
        done()
    }
}
