import SwiftUI

/// Tabs in a row that scrolls when they do not fit: my views on a phone, and those of a form. The system's
/// own has no names of any length, and no menu.
struct TabRow<Content: View, ID: Hashable>: View {
    /// The ID of the tab that shows, which is always in sight.
    let shown: ID
    @ViewBuilder var content: Content

    var body: some View {
        ScrollViewReader { scroller in
            ScrollView(.horizontal) {
                HStack(spacing: 0) { content }
                    .padding(.horizontal, 4)
            }
            .scrollIndicators(.hidden)
            .onAppear { scroller.scrollTo(shown) }
            .onChange(of: shown) { withAnimation { scroller.scrollTo(shown) } }
        }
        .fixedSize(horizontal: false, vertical: true)
        .overlay(alignment: .bottom) { Divider() }
        .accessibilityElement(children: .contain)
        .accessibilityAddTraits(.isTabBar)
    }
}

struct TabButton: View {
    let text: String
    let isShown: Bool
    /// Has something that is easily forgotten while another tab shows. What it is, in words.
    var mark: String?
    let show: () -> Void
    /// A name can be of any length.
    @ScaledMetric(relativeTo: .subheadline) private var widest = 220.0

    var body: some View {
        Button(action: show) {
            AtMostWide(width: widest) {
                HStack(spacing: 6) {
                    if let mark {
                        Image(systemName: "line.3.horizontal.decrease.circle.fill")
                            .imageScale(.small)
                            .accessibilityLabel(mark)
                    }
                    Text(text).lineLimit(1)
                }
            }
            .font(.subheadline.weight(.medium))
            .foregroundStyle(isShown ? AnyShapeStyle(.tint) : AnyShapeStyle(.secondary))
            .padding(.horizontal, 12)
            .frame(minWidth: 44, minHeight: 44)
            .overlay(alignment: .bottom) {
                if isShown { Capsule().fill(.tint).frame(height: 3).padding(.horizontal, 10) }
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isShown ? .isSelected : [])
    }
}

/// As wide as what is in it wants to be, but no wider than `width`: a row that scrolls to the side says
/// nothing of a limit by itself.
private struct AtMostWide: Layout {
    let width: Double

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        guard let content = subviews.first else { return .zero }
        let size = content.sizeThatFits(.unspecified)
        return size.width <= width ? size : content.sizeThatFits(ProposedViewSize(width: width, height: nil))
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        subviews.first?.place(at: bounds.origin, proposal: ProposedViewSize(bounds.size))
    }
}
