import Board
import Meaning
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

/// Where the buttons on the board lead.
struct ShellActions {
    var collectors: () -> Void = {}
    var pair: () -> Void = {}
    var scan: () -> Void = {}
}

struct Shell: View {
    let state: BoardState
    var actions = ShellActions()
    @State private var place = Place.now

    var body: some View {
        TabView(selection: $place) {
            ForEach(Place.allCases) { place in
                NavigationStack {
                    page(of: place)
                        .navigationTitle(place.label)
                        .navigationBarTitleDisplayMode(.inline)
                        .toolbar { toolbar(of: place) }
                }
                .tabItem { Label(place.label, systemImage: place.symbol) }
                .tag(place)
            }
        }
    }

    @ToolbarContentBuilder
    private func toolbar(of place: Place) -> some ToolbarContent {
        if let collector = state.collector {
            if collector.isOneOfSeveral {
                ToolbarItem(placement: .principal) {
                    VStack {
                        Text(place.label).font(.headline)
                        Text(collector.name).font(.caption).foregroundStyle(.secondary).lineLimit(1)
                    }
                    .accessibilityElement(children: .combine)
                }
            }
            ToolbarItem(placement: .primaryAction) {
                Button("Collectors", systemImage: "desktopcomputer", action: actions.collectors)
            }
        }
    }

    @ViewBuilder
    private func page(of place: Place) -> some View {
        if let collector = state.collector {
            VStack(spacing: 0) {
                LinkBanner(state: state, name: collector.name, actions: actions)
                Sessions(state: state, name: collector.name)
            }
        } else if state.isLoaded {
            NotPaired(text: place.notPaired, pair: actions.pair)
        }
    }
}

/// Only how many there are, until Now and the views are built.
private struct Sessions: View {
    let state: BoardState
    let name: String

    var body: some View {
        Centered {
            if state.dataAt != nil {
                let count = state.data.sessions.count
                Text(count == 1 ? "1 session" : "\(count) sessions")
                    .font(.title2.bold())
                Text("\(name) has them. This version of the app does not show them yet.")
                    .foregroundStyle(.secondary)
            } else if case .trying = state.link {
                EmptyView()
            } else {
                Text("Nothing was loaded from this collector yet.")
                    .foregroundStyle(.secondary)
            }
        }
    }
}

/// What stands between the board and the collector, and what helps. Nothing while they are connected.
struct LinkBanner: View {
    let state: BoardState
    let name: String
    let actions: ShellActions

    var body: some View {
        // Of now, whenever something changes.
        let now = Instant.now
        if let words = state.link.words(for: name, now: now, in: .current) {
            VStack(alignment: .leading, spacing: 8) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(words)
                    if let at = state.dataAt {
                        Text("What shows is from \(Texts.moment(at, now: now, in: .current)).")
                            .font(.footnote)
                            .foregroundStyle(.secondary)
                    }
                }
                .accessibilityElement(children: .combine)
                help
            }
            .font(.callout)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(Color(.secondarySystemBackground))
        }
    }

    @ViewBuilder
    private var help: some View {
        switch state.link {
        case .removed, .moved, .tokenLost: Button("Pair…", action: actions.pair).buttonStyle(.bordered)
        case .trying(_, .wrongKey): Button("Scan…", action: actions.scan).buttonStyle(.bordered)
        default: EmptyView()
        }
    }
}

private struct NotPaired: View {
    let text: String
    let pair: () -> Void

    var body: some View {
        Centered {
            Text("Not paired yet")
                .font(.title2.bold())
                .accessibilityAddTraits(.isHeader)
            Text(text)
                .foregroundStyle(.secondary)
            Button("Pair with a collector", action: pair)
                .buttonStyle(.borderedProminent)
                .controlSize(.large)
                .padding(.top, 8)
        }
    }
}

/// In the middle of its place. It scrolls for a large text size or a low window.
private struct Centered<Content: View>: View {
    @ViewBuilder var content: Content

    var body: some View {
        ViewThatFits(in: .vertical) {
            column
            ScrollView { column }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private var column: some View {
        VStack(spacing: 8) { content }
            .multilineTextAlignment(.center)
            .frame(maxWidth: 480)
            .padding(32)
    }
}

#Preview("Not paired") {
    Shell(state: SampleBoard.notPaired)
}

#Preview("Removed") {
    Shell(state: SampleBoard.with(.removed))
}
