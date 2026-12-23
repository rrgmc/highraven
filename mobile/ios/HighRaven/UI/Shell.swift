import Board
import Meaning
import SwiftUI

extension Place {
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
    /// Another collector in place of the one that shows.
    var show: (Fingerprint) -> Void = { _ in }
    /// Nil for one that this device is not paired with.
    var collectorName: (Fingerprint) -> String? = { _ in nil }
}

/// The board, in the layout that fits the width of its window.
struct Shell: View {
    let parts: BoardParts
    var actions = ShellActions()
    @Environment(\.horizontalSizeClass) private var sizeClass
    @Environment(\.dynamicTypeSize) private var textSize

    var body: some View {
        GeometryReader { window in
            // With the largest text sizes a column of browse holds a word or two.
            let hasRoom = window.size.width >= Browse.widthForTwo && !textSize.isAccessibilitySize
            layout(isWide: sizeClass == .regular && hasRoom)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .modifier(SessionMenus(parts: parts))
        .modifier(ViewPages(parts: parts))
        .environment(\.parts, parts)
        .environment(\.pillLooks, parts.board.state.data.looks ?? PillLooks())
        .environment(\.symbolLook, parts.settings.symbols)
    }

    @ViewBuilder
    private func layout(isWide: Bool) -> some View {
        let state = parts.board.state
        Group {
            if !isWide {
                PhoneLayout(parts: parts, actions: actions)
            } else if state.collector != nil {
                Browse(parts: parts, actions: actions)
            } else if state.isLoaded {
                NotPaired(text: Place.now.notPaired, pair: actions.pair)
            }
        }
    }
}

/// Now and Views at the bottom, and the details of a session over them.
private struct PhoneLayout: View {
    let parts: BoardParts
    let actions: ShellActions

    var body: some View {
        @Bindable var look = parts.look
        TabView(selection: $look.place) {
            ForEach(Place.allCases, id: \.self) { place in
                NavigationStack(path: path(of: place)) {
                    BoardPage(parts: parts, actions: actions, place: place, hasTabs: true)
                        .saysChanges(parts)
                        .navigationDestination(for: SessionTarget.self) { _ in
                            SessionPage(parts: parts, actions: actions, hasBanner: true)
                                .saysChanges(parts)
                                .navigationTitle("Session")
                                .navigationBarTitleDisplayMode(.inline)
                                .toolbar(.hidden, for: .tabBar)
                        }
                }
                .tabItem { Label(place.label, systemImage: place.symbol) }
                .tag(place)
            }
        }
    }

    /// The open session is in the desk alone, so that the other layout shows it too.
    private func path(of place: Place) -> Binding<[SessionTarget]> {
        Binding {
            place == parts.look.place ? parts.desk.open.map { [$0.target] } ?? [] : []
        } set: { path in
            if path.isEmpty && place == parts.look.place { parts.desk.close() }
        }
    }
}

/// One place of the board with its bar: the list that a phone shows alone, and browse in its middle.
struct BoardPage: View {
    let parts: BoardParts
    let actions: ShellActions
    let place: Place
    /// My views have their tabs here. Browse has them in its first column.
    var hasTabs = false
    /// The ID of the session whose details are open beside it.
    var selected: String?
    /// A place that is not seen does not follow the board.
    @State private var seen = Held<BoardState>()

    var body: some View {
        let isShown = parts.look.place == place
        let state = seen.take(parts.board.state, isHeld: !isShown)
        if let collector = state.collector {
            page(state, collector)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .safeAreaInset(edge: .top, spacing: 0) {
                    VStack(spacing: 0) {
                        LinkBanner(state: state, name: collector.name, actions: actions)
                        if hasTabs && place == .views { ViewTabs(parts: parts) }
                    }
                }
                .navigationTitle(title)
                .navigationBarTitleDisplayMode(.inline)
                .toolbar { toolbar(collector) }
                .modifier(Search(look: parts.look, place: place))
        } else if state.isLoaded {
            NotPaired(text: place.notPaired, pair: actions.pair)
        }
    }

    private var view: SavedView? { parts.look.shownView(of: parts.views.views) }

    private var title: String { place == .now || hasTabs ? place.label : view?.shownName ?? place.label }

    @ViewBuilder
    private func page(_ state: BoardState, _ collector: ShownCollector) -> some View {
        let search = SessionSearch(parts.look.search)
        if state.dataAt == nil {
            if case .trying = state.link {
                Color.clear
            } else {
                EmptyList(title: "Nothing was loaded from this collector yet.")
                    .frame(maxHeight: .infinity, alignment: .top)
            }
        } else if place == .now {
            NowPage(state: state, search: search, look: parts.look, selected: selected)
        } else if let view {
            ViewsPage(
                shown: ShownView(state: state, view: view, parts: parts, search: search, selected: selected)
            )
            .background {
                if hasTabs { SwipeWatch { places in withAnimation { parts.viewDesk.show(by: places) } } }
            }
        }
    }

    @ToolbarContentBuilder
    private func toolbar(_ collector: ShownCollector) -> some ToolbarContent {
        if collector.isOneOfSeveral {
            ToolbarItem(placement: .principal) {
                BarTitle(title: title, below: collector.name)
            }
        }
        if place == .views {
            ToolbarItem(placement: .primaryAction) { ViewFormButton(view: view, parts: parts) }
        }
        ToolbarItem(placement: .primaryAction) {
            Button("Collectors", systemImage: "desktopcomputer", action: actions.collectors)
        }
    }
}

/// The title of a page, and what it is about.
struct BarTitle: View {
    let title: String
    let below: String

    var body: some View {
        VStack {
            Text(title).font(.headline)
            Text(below).font(.caption).foregroundStyle(.secondary).lineLimit(1)
        }
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isHeader)
    }
}

/// The same search for both places.
private struct Search: ViewModifier {
    @Bindable var look: BoardLook
    let place: Place

    func body(content: Content) -> some View {
        content
            .searchable(
                text: $look.search, isPresented: isPresented, placement: .navigationBarDrawer(displayMode: .always),
                prompt: "Title, project, branch, #123…"
            )
            // No learning from what is typed: it can be the title of a session.
            .autocorrectionDisabled()
            .textInputAutocapitalization(.never)
    }

    private var isPresented: Binding<Bool> {
        Binding {
            look.isSearching && look.place == place
        } set: {
            if look.place == place { look.isSearching = $0 }
        }
    }
}

/// What stands between the board and the collector, and what helps. Nothing while they are connected.
struct LinkBanner: View {
    let state: BoardState
    let name: String
    let actions: ShellActions
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.timeZone) private var zone

    var body: some View {
        // Of now, whenever something changes.
        let moment = Moment(now: fixedNow ?? .now, zone: zone)
        if let words = state.link.words(for: name, now: moment.now, in: zone) {
            VStack(alignment: .leading, spacing: 8) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(words)
                    if let at = state.dataAt {
                        Text("What shows is from \(moment.text(at)).")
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
struct Centered<Content: View>: View {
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

// A release has no Sample.
#if DEBUG
    #Preview("Not paired") { Sample.notPaired.view }

    #Preview("Now") { Sample.now.view }

    #Preview("Removed") { Sample.removed.view }
#endif
