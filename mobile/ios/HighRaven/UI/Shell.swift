import SwiftUI

/// The two places at the bottom of the phone's layout.
enum Place: CaseIterable, Identifiable {
    case now
    case views

    var id: Self { self }

    var label: String {
        switch self {
        case .now: "Now"
        case .views: "Views"
        }
    }

    var symbol: String {
        switch self {
        case .now: "smallcircle.filled.circle"
        case .views: "rectangle.stack"
        }
    }

    var notPaired: String {
        switch self {
        case .now: "What waits for you shows here once this device is paired with a collector."
        case .views: "Your views of the sessions show here once this device is paired with a collector."
        }
    }
}

struct Shell: View {
    @State private var place = Place.now

    var body: some View {
        TabView(selection: $place) {
            ForEach(Place.allCases) { place in
                NotPaired(text: place.notPaired)
                    .tabItem { Label(place.label, systemImage: place.symbol) }
                    .tag(place)
            }
        }
    }
}

private struct NotPaired: View {
    let text: String

    var body: some View {
        // It scrolls for a large text size or a low window.
        ViewThatFits(in: .vertical) {
            content
            ScrollView { content }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private var content: some View {
        VStack(spacing: 8) {
            Text("Not paired yet")
                .font(.title2.bold())
                .accessibilityAddTraits(.isHeader)
            Text(text)
                .foregroundStyle(.secondary)
        }
        .multilineTextAlignment(.center)
        .frame(maxWidth: 480)
        .padding(32)
    }
}

#Preview {
    Shell()
}
