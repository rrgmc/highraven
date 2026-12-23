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
