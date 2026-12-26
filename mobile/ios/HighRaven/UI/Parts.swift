import Meaning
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

    /// While this shows and the app is in front, the screen does not go dark by itself.
    func keepsScreenOn(_ isOn: Bool = true) -> some View { modifier(KeepsScreenOn(isOn: isOn)) }
}

private struct KeepsScreenOn: ViewModifier {
    let isOn: Bool
    @State private var id = UUID()
    @Environment(\.scenePhase) private var phase

    func body(content: Content) -> some View {
        let isWanted = isOn && phase == .active
        content
            .onAppear { ScreenKeeper.shared.set(id, isWanted) }
            .onChange(of: isWanted) { ScreenKeeper.shared.set(id, isWanted) }
            .onDisappear { ScreenKeeper.shared.set(id, false) }
    }
}

/// The screen stays on for as long as one part of the app wants it: pairing can come and go over the board.
@MainActor
final class ScreenKeeper {
    static let shared = ScreenKeeper { UIApplication.shared.isIdleTimerDisabled = $0 }

    private var wanting: Set<UUID> = []
    private let keepOn: (Bool) -> Void

    init(keepOn: @escaping (Bool) -> Void) {
        self.keepOn = keepOn
    }

    func set(_ id: UUID, _ isWanted: Bool) {
        if isWanted { wanting.insert(id) } else { wanting.remove(id) }
        keepOn(!wanting.isEmpty)
    }
}

struct SectionTitle: View {
    let text: String
    /// When the text is not one to read aloud.
    var spoken: String?

    init(_ text: String, spoken: String? = nil) {
        self.text = text
        self.spoken = spoken
    }

    var body: some View {
        Text(text)
            .font(.headline)
            .accessibilityLabel(spoken ?? text)
            .accessibilityAddTraits(.isHeader)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.top, 16)
            .padding(.bottom, 8)
    }
}

/// Why a list is empty, at its top.
struct EmptyList: View {
    let title: String
    var texts: [String] = []

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title)
                .font(.title3.bold())
                .accessibilityAddTraits(.isHeader)
            ForEach(texts, id: \.self) { Text($0).font(.subheadline).foregroundStyle(.secondary) }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(16)
    }
}

struct LinkButton: View {
    let text: String
    let kind: LinkKind
    let link: String
    let pressed: () -> Void
    @Environment(\.parts) private var parts

    init(_ text: String, _ kind: LinkKind, _ link: String, pressed: @escaping () -> Void = {}) {
        self.text = text
        self.kind = kind
        self.link = link
        self.pressed = pressed
    }

    var body: some View {
        Button(text) {
            pressed()
            parts?.links.open(kind, link)
        }
        .buttonStyle(.bordered)
        .accessibilityAddTraits(.isLink)
    }
}

/// A heading that folds what is under it.
struct FoldRow<Content: View>: View {
    let isUnfolded: Bool
    let fold: () -> Void
    @ViewBuilder var content: Content

    var body: some View {
        Button(action: fold) {
            HStack(spacing: 8) {
                Image(systemName: "chevron.right")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(.secondary)
                    .rotationEffect(.degrees(isUnfolded ? 90 : 0))
                    .accessibilityHidden(true)
                content
            }
            .frame(maxWidth: .infinity, minHeight: 28, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
            .contentShape(.rect)
        }
        .buttonStyle(Tappable())
        .accessibilityAddTraits(.isHeader)
        .accessibilityValue(isUnfolded ? "Unfolded" : "Folded")
        .accessibilityHint(isUnfolded ? "Folds it" : "Unfolds it")
    }
}
