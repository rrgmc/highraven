import Board
import SwiftUI

/// The details of the open session, drawn in from the right over what shows. The board has it, and browse
/// unless its details are beside the list.
struct DetailsDrawer<Content: View>: View {
    let parts: BoardParts
    let actions: ShellActions
    /// Of the window.
    let width: Double
    @ViewBuilder let content: Content
    @ScaledMetric(relativeTo: .body) private var detailsWidth = 560.0

    var body: some View {
        let isOpen = parts.desk.open != nil
        ZStack(alignment: .trailing) {
            content
                .saysChanges(isOpen ? nil : parts)
                .accessibilityHidden(isOpen)
            details(isOpen)
        }
        .animation(.easeOut(duration: 0.25), value: isOpen)
    }

    /// No sheet of the system: the pages of a session's menu, pairing and what a link asks could not open
    /// over one.
    @ViewBuilder
    private func details(_ isOpen: Bool) -> some View {
        if isOpen {
            Color.black.opacity(0.35)
                .ignoresSafeArea()
                .onTapGesture(perform: parts.desk.close)
                .accessibilityHidden(true)
                .transition(.opacity)
            NavigationStack {
                SessionPage(parts: parts, actions: actions, hasBanner: true)
                    .saysChanges(parts)
                    .navigationTitle("Session")
                    .navigationBarTitleDisplayMode(.inline)
                    .toolbar {
                        ToolbarItem(placement: .cancellationAction) {
                            Button("Close", action: parts.desk.close).keyboardShortcut(.cancelAction)
                        }
                    }
            }
            .frame(width: min(detailsWidth, width))
            .accessibilityAction(.escape, parts.desk.close)
            .transition(.move(edge: .trailing))
        }
    }
}
