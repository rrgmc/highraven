import Board
import Meaning
import SwiftUI

/// Where the buttons on the board lead.
struct ShellActions {
    var collectors: () -> Void = {}
    var pair: () -> Void = {}
    var scan: () -> Void = {}
    /// Another collector in place of the one that shows.
    var show: (Fingerprint) -> Void = { _ in }
    /// Nil for one that this device is not paired with.
    var collectorName: (Fingerprint) -> String? = { _ in nil }
    /// Pauses everything that the app does by itself, or goes on with it.
    var pause: (Bool) -> Void = { _ in }
}

/// The board, in the layout that fits the width of its window.
struct Shell: View {
    let parts: BoardParts
    var actions = ShellActions()
    @Environment(\.horizontalSizeClass) private var sizeClass
    @Environment(\.dynamicTypeSize) private var textSize

    var body: some View {
        GeometryReader { window in
            let isWide = sizeClass == .regular && window.size.width >= Browse.widthForTwo
            let hasBoard = isWide && parts.board.state.collector != nil
            layout(isWide: isWide, width: window.size.width)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .overlay(alignment: .topTrailing) { if hasBoard { ScreenSettingsPlace(parts: parts) } }
                .keepsScreenOn(hasBoard && parts.settings.board.keepsScreenOn)
        }
        .modifier(SessionMenus(parts: parts))
        .modifier(ViewPages(parts: parts))
        .environment(\.parts, parts)
        .environment(\.pillLooks, parts.board.state.data.looks ?? PillLooks())
        .environment(\.attention, parts.board.state.data.attention)
    }

    @ViewBuilder
    private func layout(isWide: Bool, width: Double) -> some View {
        let state = parts.board.state
        let isPaired = state.collector != nil
        Group {
            if isWide && isPaired && parts.settings.board.isOn {
                BoardLayout(parts: parts, actions: actions, width: width)
            } else if !isWide || textSize.isAccessibilitySize {
                // With the largest text sizes a column of browse holds a word or two.
                PhoneLayout(parts: parts, actions: actions, hasBoard: isWide && isPaired)
            } else if isPaired {
                Browse(parts: parts, actions: actions, width: width)
            } else if state.isLoaded {
                NotPaired(pair: actions.pair)
            }
        }
    }
}

/// My views, a tab each, and the details of a session over them.
private struct PhoneLayout: View {
    let parts: BoardParts
    let actions: ShellActions
    /// The window has room for the board.
    let hasBoard: Bool

    var body: some View {
        NavigationStack(path: path) {
            BoardPage(parts: parts, actions: actions, hasTabs: true, hasBoard: hasBoard)
                .saysChanges(parts)
                .navigationDestination(for: SessionTarget.self) { _ in
                    SessionPage(parts: parts, actions: actions)
                        .saysChanges(parts)
                        .navigationTitle("Session")
                        .navigationBarTitleDisplayMode(.inline)
                }
        }
    }

    /// The open session is in the desk alone, so that the other layout shows it too.
    private var path: Binding<[SessionTarget]> {
        Binding {
            parts.desk.open.map { [$0.target] } ?? []
        } set: { path in
            if path.isEmpty { parts.desk.close() }
        }
    }
}

/// The view that shows, with its bar: the list that a phone shows alone, and browse beside its views.
struct BoardPage: View {
    let parts: BoardParts
    let actions: ShellActions
    /// My views have their tabs here. Browse has them in its first column.
    var hasTabs = false
    /// The board is offered here.
    var hasBoard = false
    /// The ID of the session whose details are open beside it.
    var selected: String?

    var body: some View {
        let state = parts.board.state
        if let collector = state.collector {
            page(state)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .safeAreaInset(edge: .top, spacing: 0) {
                    VStack(spacing: 0) {
                        LinkBanner(state: state, name: collector.name, actions: actions)
                        ForgeBanner(state: state, look: parts.look)
                        if hasTabs { ViewTabs(parts: parts) }
                    }
                }
                .navigationTitle(title)
                .navigationBarTitleDisplayMode(.inline)
                .toolbar { toolbar(collector) }
                .modifier(Search(look: parts.look))
        } else if state.isLoaded {
            NotPaired(pair: actions.pair)
        }
    }

    private var view: SavedView? { parts.look.shownView(of: parts.views.views) }

    /// The tabs say the name of the view.
    private var title: String { hasTabs ? "High Raven" : view?.shownName ?? "" }

    @ViewBuilder
    private func page(_ state: BoardState) -> some View {
        ViewOnBoard(
            state: state, view: view, parts: parts, search: SessionSearch(parts.look.search), selected: selected
        )
        .background {
            if hasTabs {
                SwipeWatch { places in withAnimation { parts.viewDesk.show(by: places) } }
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
        PauseButton(parts: parts, actions: actions)
        ToolbarItem(placement: .primaryAction) { ViewFormButton(view: view, parts: parts) }
        WindowButtons(parts: parts, actions: actions, hasBoard: hasBoard)
    }
}

extension LinkState {
    /// Nil where a pause changes nothing, as this device has to be paired again.
    var isPaused: Bool? {
        switch self {
        case .paused: true
        case .closed, .connected, .trying: false
        case .removed, .moved, .tokenLost: nil
        }
    }
}

/// Pauses with one tap, and resumes with another. At the start of the bar of every layout.
struct PauseButton: ToolbarContent {
    let parts: BoardParts
    let actions: ShellActions

    var body: some ToolbarContent {
        if let isPaused = parts.board.state.link.isPaused {
            ToolbarItem(placement: .topBarLeading) {
                Button(PauseWords.of(isPaused), systemImage: PauseWords.symbol(isPaused)) { actions.pause(!isPaused) }
            }
        }
    }
}

/// The last ones in the bar of every layout, so that they stay in their place when the board comes or goes.
struct WindowButtons: ToolbarContent {
    let parts: BoardParts
    let actions: ShellActions
    /// The window has room for the board.
    var hasBoard = true

    var body: some ToolbarContent {
        if hasBoard {
            ToolbarItem(placement: .primaryAction) {
                Button("Screen settings", systemImage: "gearshape") { parts.look.showsScreenSettings = true }
            }
            ToolbarItem(placement: .primaryAction) { BoardToggle(parts: parts) }
        }
        ToolbarItem(placement: .primaryAction) {
            Button("Collectors", systemImage: "desktopcomputer", action: actions.collectors)
        }
    }
}

private enum PauseWords {
    static func of(_ isPaused: Bool) -> String { isPaused ? "Resume" : "Pause updates and notifications" }
    static func symbol(_ isPaused: Bool) -> String { isPaused ? "play.fill" : "pause" }
}

/// One view, once there is something to show of the collector.
struct ViewOnBoard: View {
    let state: BoardState
    /// Nil shows nothing. There is always one, but for a moment as it goes.
    let view: SavedView?
    let parts: BoardParts
    var search = SessionSearch()
    /// The ID of the session whose details are open beside it.
    var selected: String?

    var body: some View {
        if state.dataAt == nil {
            if case .trying = state.link {
                Color.clear
            } else {
                EmptyList(title: "Nothing was loaded from this collector yet.")
                    .frame(maxHeight: .infinity, alignment: .top)
            }
        } else if let view {
            ViewsPage(
                shown: ShownView(state: state, view: view, parts: parts, search: search, selected: selected))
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

/// The same search for every view.
private struct Search: ViewModifier {
    @Bindable var look: BoardLook

    func body(content: Content) -> some View {
        content
            .searchable(
                text: $look.search, isPresented: $look.isSearching,
                placement: .navigationBarDrawer(displayMode: .always), prompt: "Title, project, branch, #123…"
            )
            // No learning from what is typed: it can be the title of a session.
            .autocorrectionDisabled()
            .textInputAutocapitalization(.never)
    }
}

/// What stands between the board and the collector, and what helps. Nothing while they are connected.
struct LinkBanner: View {
    let state: BoardState
    let name: String
    let actions: ShellActions
    /// To be read from the desk.
    var isLarge = false
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.timeZone) private var zone

    var body: some View {
        if state.link.words(for: name, now: .now, in: zone) != nil {
            // A time of yesterday has its day too, and the board can stand there overnight.
            TimelineView(.periodic(from: Calendar.current.startOfDay(for: .now), by: 86_400)) { _ in
                // Of now, whenever something changes.
                let moment = Moment(now: fixedNow ?? .now, zone: zone)
                banner(state.link.words(for: name, now: moment.now, in: zone) ?? "", moment)
            }
        }
    }

    private func banner(_ words: String, _ moment: Moment) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text(words).font(isLarge ? .title2.bold() : .callout)
                if let at = state.dataAt {
                    Text("What shows is from \(moment.text(at)).")
                        .font(isLarge ? .title3 : .footnote)
                        .foregroundStyle(isLarge ? AnyShapeStyle(Tone.attention.ink) : AnyShapeStyle(.secondary))
                }
            }
            .accessibilityElement(children: .combine)
            help
        }
        .font(.callout)
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.horizontal, 16)
        .padding(.vertical, 12)
        .foregroundStyle(isLarge ? AnyShapeStyle(Tone.attention.ink) : AnyShapeStyle(.primary))
        .background(isLarge ? Tone.attention.fill : Color(.secondarySystemBackground))
    }

    @ViewBuilder
    private var help: some View {
        switch state.link {
        case .removed, .moved, .tokenLost: Button("Pair…", action: actions.pair).buttonStyle(.bordered)
        case .paused: Button("Resume") { actions.pause(false) }.buttonStyle(.bordered)
        case .trying(_, .wrongKey): Button("Scan…", action: actions.scan).buttonStyle(.bordered)
        default: EmptyView()
        }
    }
}

/// Which tokens for GitHub and GitLab do not work, so that what the sessions show of them is old. Until one has read it.
struct ForgeBanner: View {
    let state: BoardState
    let look: BoardLook

    var body: some View {
        // Without the collector nobody knows, and the other banner says what is wrong.
        let troubles = state.isLive ? state.data.forgeTroubles : nil
        let shown = (troubles ?? []).filter { !look.dismissedTroubles.contains($0.key) }
        VStack(spacing: 0) { if !shown.isEmpty { banner(shown) } }
            // What is over can be told again.
            .onChange(of: troubles) {
                if let troubles { look.dismissedTroubles.formIntersection(troubles.map(\.key)) }
            }
    }

    private func banner(_ shown: [ForgeTrouble]) -> some View {
        AtMoment(state: state) { moment in
            VStack(alignment: .leading, spacing: 8) {
                ForEach(shown, id: \.key) { Text(Texts.forgeTrouble($0, now: moment.now, in: moment.zone)) }
                if shown.contains(where: { $0.trouble == ForgeTrouble.rejected }) {
                    Text(Self.newToken).font(.footnote).foregroundStyle(.secondary)
                }
                Button("Dismiss") { look.dismissedTroubles.formUnion(shown.map(\.key)) }.buttonStyle(.bordered)
            }
            .font(.callout)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(Color(.secondarySystemBackground))
        }
    }

    private static let newToken =
        "On a computer, the window of High Raven has the page for a new token: Settings > GitHub and GitLab."
}

private struct NotPaired: View {
    let pair: () -> Void

    var body: some View {
        Centered {
            Text("Not paired yet")
                .font(.title2.bold())
                .accessibilityAddTraits(.isHeader)
            Text("Your views of the sessions show here once this device is paired with a collector.")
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
