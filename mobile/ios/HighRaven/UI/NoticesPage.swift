import Board
import SwiftUI
import UIKit

private let nothingWhileClosed =
    "Nothing comes while High Raven is closed, or while another app has taken its place, as it has no "
    + "connection to your collector then."

/// Once, after the first pairing: why, before the system asks.
struct NoticeQuestionPage: View {
    let ask: () async -> Void
    let later: () -> Void

    var body: some View {
        Reading {
            Heading("Know when a session waits for you")
            Explanation(
                "Your collector says when a session has a question, or when its pull request needs you. High Raven can "
                    + "show that as a notification while it is open. For that, this device wants your permission.")
            Explanation(
                nothingWhileClosed
                    + " The app ntfy can notify you then. More about it is under Collectors > Notifications.")
            MainButton("Go on") { Task { await ask() } }
            OtherButton("Not now", action: later)
        }
        .navigationTitle("Notifications")
        .navigationBarTitleDisplayMode(.inline)
    }
}

/// What the notifications do, and what they do not.
struct NoticesPage: View {
    /// Nil until the system has said it.
    let permission: NoticePermission?
    let ask: () async -> Void

    var body: some View {
        Reading {
            switch permission {
            case .canAsk:
                Explanation("High Raven may not show notifications yet.")
                MainButton("Allow…") { Task { await ask() } }
                Divider()
            case .refused:
                Explanation(
                    "High Raven may not show notifications. To allow them, turn on Allow Notifications in "
                        + "\(noticesPlace).")
                SettingsButton(page: UIApplication.openNotificationSettingsURLString)
                Divider()
            case .allowed, nil: EmptyView()
            }
            Heading("While High Raven is open")
            Explanation(
                "Your collector decides what is worth a notification, and when. A question has to wait for 5 seconds "
                    + "first, or for a minute when its answer can wait, unless its settings say other times. There is one notification for each session, and it "
                    + "goes away once the matter is settled. A tap on it opens the session.")
            Explanation(
                "While a Focus is on, such as Do Not Disturb, one can come without a banner. It is in the "
                    + "Notification Center then.")
            Heading("While it is closed")
            Explanation(
                nothingWhileClosed + " What showed before stays until you open High Raven again, also when it is "
                    + "settled.")
            Explanation(
                "The app ntfy can notify you then. Your collector sends it the same notifications, without the question, and a "
                    + "tap on one opens the session here. The install guide of High Raven says how to set it up. While "
                    + "High Raven is open, each one then comes twice.")
            if permission == .allowed {
                Heading("Sound and locked screen")
                Explanation(
                    "A notification has the title of the session and its question. Show Previews says whether a locked "
                        + "screen shows them, or only words such as “Needs input”. It is in \(noticesPlace), with the "
                        + "sound, and there you can turn the notifications off.")
                SettingsButton(page: UIApplication.openNotificationSettingsURLString)
            }
        }
        .navigationTitle("Notifications")
        .navigationBarTitleDisplayMode(.inline)
    }
}

#if DEBUG
    #Preview("Question") { Sample.noticeQuestion.view }

    #Preview("Refused") { Sample.noticesRefused.view }
#endif
