import Board
import Meaning
import SwiftUI

extension Release {
    /// Says that there is one.
    var words: String { "Version \(version) is available" }
}

extension UpdateState {
    /// The version that runs.
    var versionWords: String { "You have version \(current)." }

    /// What came of a check that was asked for. Nil when there is nothing to say but the release.
    var answerWords: String? {
        switch answer {
        case .none: nil
        case .asking: "Asking GitHub…"
        // One that has no app for this device is not told of.
        case .latest: "There is no newer version of this app."
        case .failed: "High Raven could not check for updates."
        }
    }
}

struct UpdatesPage: View {
    let state: UpdateState
    var setOn: (Bool) -> Void = { _ in }
    var check: () async -> Void = {}
    var open: (Release) -> Void = { _ in }

    var body: some View {
        Reading {
            Explanation(state.versionWords)
            Toggle("Check for updates once a day", isOn: Binding(get: { state.isOn }, set: setOn))
            Explanation(
                "High Raven then asks GitHub for the latest version when you open the app. It sends only the version "
                    + "that you have.")
            OtherButton("Check now") { Task { await check() } }
                .disabled(state.answer == .asking)
            if let words = state.answerWords { Text(words) }
            if let release = state.release {
                Divider()
                Heading(release.words)
                Explanation("Its page has the file. You sign and install it as you did with this version.")
                MainButton("Open its page") { open(release) }
                if !release.notes.isEmpty { Text(release.notes) }
            }
        }
        .onChange(of: state.answer) { before, _ in
            // The words come far from the button. A release has none, so its heading is said.
            guard before == .asking, let words = state.answerWords ?? state.release?.words else { return }
            AccessibilityNotification.Announcement(words).post()
        }
        .navigationTitle("Updates")
        .navigationBarTitleDisplayMode(.inline)
    }
}

/// The notice over the board, once for each version.
struct UpdateNotice: ViewModifier {
    let state: UpdateState
    /// Whether nothing else is over the board.
    let isHere: Bool
    let open: (Release) -> Void
    /// For either button.
    let dismiss: () -> Void

    private var release: Release? { isHere && state.isNews ? state.release : nil }

    func body(content: Content) -> some View {
        // What takes the place of the notice does not answer it.
        let isShown = Binding(get: { release != nil }, set: { if !$0 && release != nil { dismiss() } })
        content.alert(release?.words ?? "", isPresented: isShown, presenting: release) { release in
            Button("Open its page") { open(release) }
            Button("Later", role: .cancel) {}
        } message: { release in
            Text(release.notes.isEmpty ? state.versionWords : "\(state.versionWords)\n\n\(release.notes)")
        }
    }
}

#if DEBUG
    #Preview("Updates") { Sample.updates.view }

    #Preview("Notice") { Sample.updateNotice.view }
#endif
