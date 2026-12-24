import SwiftUI
import UIKit

/// Text to read, in a column that is never too wide. It scrolls when it has to.
struct Reading<Content: View>: View {
    @ViewBuilder var content: Content

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) { content }
                .frame(maxWidth: 560, alignment: .leading)
                .padding(24)
                .frame(maxWidth: .infinity)
        }
    }
}

struct Heading: View {
    let text: String

    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
            .font(.title2.bold())
            .accessibilityAddTraits(.isHeader)
    }
}

struct Explanation: View {
    let text: String

    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
    }
}

/// In a row, and with the largest text sizes, which leave no room for that, below each other.
struct Beside<Content: View>: View {
    var alignment = VerticalAlignment.center
    var spacing = 8.0
    @ViewBuilder var content: Content
    @Environment(\.dynamicTypeSize) private var size

    var body: some View {
        let layout =
            size.isAccessibilitySize
            ? AnyLayout(VStackLayout(alignment: .leading, spacing: 4))
            : AnyLayout(HStackLayout(alignment: alignment, spacing: spacing))
        layout { content }
    }
}

/// A word about what is below it, or in place of it.
struct Remark: View {
    let text: String

    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
            .quiet(lines: nil)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
    }
}

/// What failed. VoiceOver says it as it comes.
struct TryAgain: View {
    let text: String
    let again: () -> Void

    init(_ text: String, _ again: @escaping () -> Void) {
        self.text = text
        self.again = again
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Remark(text)
            Button("Try again", action: again).buttonStyle(.bordered).padding(.horizontal, 16).padding(.bottom, 8)
        }
        .onAppear { AccessibilityNotification.Announcement(text).post() }
    }
}

/// Under a list that a filter leaves empty.
struct ChangeFilter: View {
    let edit: () -> Void

    var body: some View {
        Button("Change the filter…", action: edit).buttonStyle(.bordered).padding(.horizontal, 16)
    }
}

/// The one thing to do on a page, as wide as its text.
struct MainButton: View {
    let text: String
    let action: () -> Void

    init(_ text: String, action: @escaping () -> Void) {
        self.text = text
        self.action = action
    }

    var body: some View {
        Button(action: action) {
            Text(text).frame(maxWidth: .infinity)
        }
        .buttonStyle(.borderedProminent)
        .controlSize(.large)
    }
}

struct OtherButton: View {
    let text: String
    let action: () -> Void

    init(_ text: String, action: @escaping () -> Void) {
        self.text = text
        self.action = action
    }

    var body: some View {
        Button(action: action) {
            Text(text).frame(maxWidth: .infinity)
        }
        .buttonStyle(.bordered)
        .controlSize(.large)
    }
}

/// To the page of this app in the settings. iPadOS 17 may open another one, so the way there is in
/// words too, wherever this is.
struct SettingsButton: View {
    var text = "Open the settings"
    var page = UIApplication.openSettingsURLString
    @Environment(\.openURL) private var openURL

    var body: some View {
        OtherButton(text) {
            if let link = URL(string: page) { openURL(link) }
        }
    }
}

extension View {
    /// Shows `message` until it is read. Only what is in front can show it.
    func says(_ message: Binding<String?>, isHere: Bool = true) -> some View {
        let isShown = Binding(
            get: { isHere && message.wrappedValue != nil }, set: { if !$0 { message.wrappedValue = nil } })
        return alert(message.wrappedValue ?? "", isPresented: isShown) { Button("OK") {} }
    }

    /// While this shows, the screen does not go dark by itself.
    func keepsScreenOn() -> some View {
        onAppear { UIApplication.shared.isIdleTimerDisabled = true }
            .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
}
