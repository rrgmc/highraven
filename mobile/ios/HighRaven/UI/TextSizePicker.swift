import Board
import SwiftUI
import UIKit

/// The choice of the text size. It names the system's too, so that one can compare.
struct TextSizePicker: View {
    let size: TextSize?
    let set: (TextSize?) -> Void
    /// The app's, as the window has the one that was chosen.
    @State private var system = UIApplication.shared.preferredContentSizeCategory

    var body: some View {
        Picker("Text size", selection: Binding(get: { size }, set: { set($0) })) {
            Text(system.systemWords).tag(TextSize?.none)
            ForEach(TextSize.allCases, id: \.self) { Text($0.words).tag(TextSize?.some($0)) }
        }
        .onReceive(NotificationCenter.default.publisher(for: UIContentSizeCategory.didChangeNotification)) { _ in
            system = UIApplication.shared.preferredContentSizeCategory
        }
    }
}

extension TextSize {
    var words: String { "\(rawValue)%" }

    var category: UIContentSizeCategory {
        switch self {
        case .percent80: .extraSmall
        case .percent85: .small
        case .percent90: .medium
        case .percent100: .large
        case .percent110: .extraLarge
        case .percent120: .extraExtraLarge
        case .percent135: .extraExtraExtraLarge
        case .percent160: .accessibilityMedium
        }
    }
}

extension UIContentSizeCategory {
    /// The choice that follows the system, with the percentage that the Control Center shows for its size.
    var systemWords: String {
        let larger: [UIContentSizeCategory: Int] = [
            .accessibilityLarge: 190, .accessibilityExtraLarge: 235, .accessibilityExtraExtraLarge: 275,
            .accessibilityExtraExtraExtraLarge: 310,
        ]
        let percent = TextSize.allCases.first { $0.category == self }?.rawValue ?? larger[self]
        return percent.map { "Same as the system (\($0)%)" } ?? "Same as the system"
    }
}

extension View {
    /// Sets the text size of the whole scene. SwiftUI's own `dynamicTypeSize` would not reach the sheets and the
    /// alerts, which are not in this view.
    func textSize(_ size: TextSize?) -> some View { background(SceneTextSize(size: size)) }
}

private struct SceneTextSize: UIViewRepresentable {
    let size: TextSize?

    func makeUIView(context: Context) -> Setter { Setter() }
    func updateUIView(_ view: Setter, context: Context) { view.size = size }

    final class Setter: UIView {
        var size: TextSize? { didSet { if size != oldValue { apply() } } }

        /// Before the first picture, so that the app does not begin in the other size.
        override func didMoveToWindow() {
            super.didMoveToWindow()
            apply()
        }

        private func apply() {
            guard let scene = window?.windowScene else { return }
            if let size {
                scene.traitOverrides.preferredContentSizeCategory = size.category
            } else {
                scene.traitOverrides.remove(UITraitPreferredContentSizeCategory.self)
            }
        }
    }
}
