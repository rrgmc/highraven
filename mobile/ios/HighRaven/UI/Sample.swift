#if DEBUG
    import Board
    import Meaning
    import SwiftUI
    import UIKit

    /// The screens with invented data, to look at them without a collector: start the app with
    /// `-sample <name>`, and with `-turned YES` to see them on their side, or with `-scrolled YES` to see the end
    /// of a page. `-layout <ID>` makes a built-in session layout the default, such as `compact`, or one with the
    /// choices of a layout's file: `-layout '{"summary": false}'`.
    enum Sample: String, CaseIterable {
        case now, nowIdle, screenSettings, nothing, old, search, views, unknownView, many, live
        case board, boardOld, boardRemoved, boardNothing, boardOpen, boardSettings, boardMore, boardStill, boardLive
        case manyViews, form, formPlace, formView, viewLayout, addView, renameView, deleteView, nothingInView
        case counts, countsLines, countsCards, countsTable, countsWide, countsOpen, countsForm
        case groupIcons, countsIcons, countsTableIcons
        case activity, activityEmpty, activityOffline, notifications, activityForm
        case hours, hoursUnfolded, hoursYesterday, hoursOffline, hoursForm
        case usage, usageNone, usageForm
        case tokenTrouble
        case details, tests, progress, turnFailed, merged, archived, gone, elsewhere, notThere, bright
        case onHold, byAttention, note, noteEnded, rename
        case archiving, undo, refusedChange, categories, pills, pill, icons
        case paused, boardPaused, notPaired, noAnswer, notAllowed, removed, moved
        case collectors, pair, cameraRefused, offer, connecting, compare, confirmed, localNetwork, failed, paired
        case scan
        case layouts, layout, layoutBuiltIn, layoutDelete
        case noticeQuestion, notices, noticesNotAsked, noticesRefused, licenses, license
        case updates, updatesNone, updateNotice

        static var asked: Sample? { UserDefaults.standard.string(forKey: "sample").flatMap(Sample.init) }

        @MainActor
        private static func setLayout(_ layouts: LayoutList) {
            // UserDefaults has no value for one in braces, as it reads that as a property list.
            let arguments = ProcessInfo.processInfo.arguments
            guard let at = arguments.firstIndex(of: "-layout"), at + 1 < arguments.count else { return }
            let text = arguments[at + 1]
            layouts.change {
                if let choices = jsonObject(of: text) { $0.add(text, name: "Asked", look: SessionLook(json: choices)) }
                $0.setDefault(text)
            }
        }

        private static let target = PairingTarget(
            addresses: [Address(host: "192.0.2.10", port: usualPort)], fingerprint: SampleBoard.home.fingerprint,
            name: "Home")

        /// With the clock and the zone of the invented day.
        @MainActor
        var view: some View {
            Turned(content: { screen })
                .environment(\.fixedNow, hasClock ? nil : SampleBoard.now).environment(\.timeZone, .gmt)
                .task { if UserDefaults.standard.bool(forKey: "scrolled") { await Self.scroll() } }
        }

        /// To measure what the board costs: its times go on as those of a real one.
        private var hasClock: Bool { self == .boardStill || self == .boardLive }

        /// Makes the screen once, and not while it is drawn: drawing reads the session that a screen opens, so each
        /// change of that session would make another screen with a session of its own, without end. When asked, the
        /// phone is on its side before, as the system does not turn one whose sheet is open. An iPad stays as it is.
        private struct Turned<Content: View>: View {
            let content: () -> Content
            @State private var made: Content?
            private let isTurned = UserDefaults.standard.bool(forKey: "turned")

            var body: some View {
                if let made {
                    made
                } else {
                    Color.clear
                        .onAppear { if !isTurned { made = content() } }
                        .task {
                            guard isTurned else { return }
                            for case let scene as UIWindowScene in UIApplication.shared.connectedScenes {
                                scene.requestGeometryUpdate(.iOS(interfaceOrientations: .landscapeRight)) { _ in }
                            }
                            try? await Task.sleep(for: .seconds(1))
                            made = content()
                        }
                }
            }
        }

        /// To the end of the list that is in front.
        @MainActor
        private static func scroll() async {
            // Once the page is there.
            try? await Task.sleep(for: .seconds(3))
            for case let scene as UIWindowScene in UIApplication.shared.connectedScenes {
                var top = scene.keyWindow?.rootViewController
                while let next = top?.presentedViewController { top = next }
                var views = top.map { [$0.view!] } ?? []
                while !views.isEmpty {
                    let view = views.removeFirst()
                    if let list = view as? UICollectionView {
                        // The first time its height is a guess.
                        for _ in 1...3 {
                            let end = list.contentSize.height + list.adjustedContentInset.bottom - list.bounds.height
                            list.setContentOffset(CGPoint(x: 0, y: end), animated: false)
                            list.layoutIfNeeded()
                        }
                        break
                    }
                    views += view.subviews
                }
            }
        }

        @MainActor @ViewBuilder
        private var screen: some View {
            switch self {
            case .now: shell(SampleBoard.busy)
            case .nowIdle:
                shell(SampleBoard.busy) {
                    $0.viewDesk.change {
                        $0.change("now") { (one: inout SessionListSettings) in one.collapse(all: []) }
                    }
                }
            case .screenSettings: shell(SampleBoard.busy) { $0.look.showsScreenSettings = true }
            case .nothing:
                shell(BoardState(collector: SampleBoard.home, link: .connected, dataAt: .now, isLoaded: true))
            case .old: shell(Self.oldBoard)
            case .search:
                shell(SampleBoard.busy) {
                    $0.look.search = "map"
                    $0.look.isSearching = true
                }
            case .views: shell(SampleBoard.busy) { $0.look.view = "by-project" }
            case .unknownView:
                shell(SampleBoard.busy) {
                    $0.viewDesk.change { $0.add(SavedView(id: "x", name: "Later", type: "later")) }
                    $0.look.view = "x"
                }
            case .board: board(SampleBoard.busy)
            case .boardOld: board(Self.oldBoard)
            case .paused: shell(SampleBoard.with(.paused(since: SampleBoard.now)))
            case .boardPaused: board(SampleBoard.with(.paused(since: SampleBoard.now)))
            case .boardRemoved: board(SampleBoard.with(.removed))
            case .boardNothing:
                board(BoardState(collector: SampleBoard.home, link: .connected, dataAt: .now, isLoaded: true))
            case .boardOpen:
                board(SampleBoard.busy) {
                    $0.open(SessionTarget("claude:search", of: SampleBoard.home.fingerprint))
                }
            case .boardSettings: board(SampleBoard.busy) { $0.look.showsScreenSettings = true }
            case .boardMore: board(SampleBoard.busy) { $0.look.column = 1 }
            case .boardStill: board(SampleBoard.many(600))
            case .boardLive: board(SampleBoard.many(600)) { Self.keepChanging($0) }
            case .manyViews: views { $0.show("4") }
            case .form: views { $0.openForm("4") }
            case .formPlace: sessionsForm(.filter(.place))
            case .formView: sessionsForm(.own)
            case .viewLayout: views { $0.openForm("4", isAboutTheLayout: true) }
            case .addView: views { $0.openAdd() }
            case .renameView: views { $0.openRename("4") }
            case .deleteView: views { $0.askToDelete("4") }
            case .nothingInView: views { $0.show("5") }
            case .counts: view(.counts)
            case .countsLines: counts(.lines)
            case .countsCards: counts(.cards)
            case .countsTable: counts(.table)
            case .countsWide: counts(.table, by: [.machine, .project, .status])
            case .groupIcons:
                shell(SampleBoard.busy) { parts in
                    parts.viewDesk.change { views in
                        views.change("by-project") { (one: inout SessionListSettings) in
                            (one.group, one.groupIcons) = ([.machine, .project, .agent], true)
                        }
                    }
                    parts.look.view = "by-project"
                }
            case .countsIcons: counts(.boxes, by: [.account, .project], hasIcons: true)
            case .countsTableIcons: counts(.table, by: [.project, .machine], hasIcons: true)
            case .countsOpen:
                view(.counts) {
                    let place = GroupPlace(levels: SessionCountsSettings().group, path: "project=example%2Fshop")
                    $0.look.openGroups[ViewType.counts.rawValue] = OpenGroup(
                        place: place, name: "shop", fullName: "example/shop")
                }
            case .countsForm:
                form(.counts) { CountsForm(state: $0, settings: .constant(SessionCountsSettings()), start: .own) }
            case .activity: view(.activity)
            case .activityEmpty:
                view(.activity) { parts in
                    (parts.board as? SampleBoard)?.feeds = { _, _, _ in ActivityPage() }
                }
            case .activityOffline: view(.activity, SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer)))
            case .notifications: view(.notifications)
            case .activityForm:
                form(.activity) { FeedForm(state: $0, settings: .constant(FeedSettings()), start: .own) }
            case .usage: view(.usage)
            case .usageNone:
                view(.usage) { ($0.board as? SampleBoard)?.state.data.usage = [] }
            case .usageForm: form(.usage) { UsageForm(state: $0, settings: .constant(UsageSettings())) }
            case .hours: view(.hours)
            case .hoursUnfolded:
                view(.hours) { parts in
                    var place = HoursPlace()
                    place.unfolded = Set(SampleBoard.someHours.hours.compactMap { $0.start?.text })
                    parts.hours.places[Self.hoursName(parts)] = place
                }
            case .hoursYesterday:
                view(.hours) { parts in
                    let today = LocalDate(SampleBoard.now, in: .gmt)
                    (parts.board as? SampleBoard)?.days = { request in
                        if request.day == nil { return .here(SampleBoard.someHours) }
                        return .noAnswer
                    }
                    parts.hours.places[Self.hoursName(parts)] = HoursPlace(day: today.adding(days: -1))
                }
            case .hoursOffline: view(.hours, SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer)))
            case .hoursForm:
                form(.hours) { HoursForm(state: $0, settings: .constant(HoursSettings()), start: .own) }
            case .many: shell(SampleBoard.many(600)) { $0.look.view = "by-project" }
            case .live: shell(SampleBoard.many(600)) { Self.keepChanging($0) }
            case .tokenTrouble:
                shell(SampleBoard.busy) {
                    ($0.board as? SampleBoard)?.state.data.forgeTroubles = [
                        ForgeTrouble(
                            host: "github.com", kind: "github", owners: ["example"], trouble: ForgeTrouble.rejected)
                    ]
                }
            case .details: details("claude:search")
            case .tests: details("claude:tests")
            case .progress: details("claude:links")
            case .turnFailed: details("claude:export")
            case .merged: details("claude:start")
            case .archived:
                details("claude:colors") { parts in
                    (parts.board as? SampleBoard)?.sessions = { _ in
                        var session = SampleBoard.busy.data.session("claude:colors")
                        session?.isArchived = true
                        return session.map(FoundSession.here)
                    }
                }
            case .gone: details("claude:none")
            case .elsewhere: details("claude:search", of: Self.laptop)
            case .notThere: details("claude:search", of: Fingerprint(publicKey: .init("other".utf8)))
            case .bright: details("claude:login")
            case .onHold: details("claude:draft")
            case .byAttention:
                shell(SampleBoard.busy) {
                    $0.viewDesk.change { views in
                        views.change("now") { (one: inout SessionListSettings) in
                            (one.filter, one.group) = (SessionFilter(), [.attention])
                            // Most have the default level.
                            one.collapse(all: ["attention="])
                        }
                    }
                }
            case .note: menu(.note, of: "claude:draft")
            // Of one that has the default level by now.
            case .noteEnded: menu(.note)
            case .rename: menu(.title, of: "claude:links")
            case .archiving: changing(.archive(true)) { _ in try? await Task.sleep(for: .seconds(3600)) }
            case .undo: changing(.archive(true)) { $0.state.data.sessions.removeAll { $0.id == Self.changed } }
            case .refusedChange: changing(.setCategory(2), .refused)
            case .categories: menu(.categories)
            case .pills: menu(.pills)
            case .pill: menu(.pills, PillOwner(.account, "me@example.com"))
            case .icons: sheet { IconPage(chosen: "lucide:laptop") { _ in } }
            case .notPaired: shell(SampleBoard.notPaired)
            case .noAnswer: shell(SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer)))
            case .notAllowed: shell(SampleBoard.with(.trying(since: SampleBoard.now, .notAllowed)))
            case .removed: shell(SampleBoard.with(.removed))
            case .moved:
                shell(
                    SampleBoard.with(
                        .moved(to: NamedCollector(name: "Laptop", fingerprint: SampleBoard.home.fingerprint))))
            case .layouts: layouts()
            case .layout: layouts(Self.ownLayout)
            case .layoutBuiltIn: layouts("compact")
            case .layoutDelete: layouts(leaving: Self.ownLayout)
            case .collectors:
                sheet {
                    SampleCollectors(collectors: Self.several, updates: Self.newer.versionWords)
                }
            case .noticeQuestion: sheet { NoticeQuestionPage(ask: {}, later: {}) }
            case .notices: sheet { NoticesPage(permission: .allowed) {} }
            case .noticesNotAsked: sheet { NoticesPage(permission: .canAsk) {} }
            case .noticesRefused: sheet { NoticesPage(permission: .refused) {} }
            case .updates: sheet { UpdatesPage(state: Self.newer) }
            case .updatesNone: sheet { UpdatesPage(state: UpdateState(current: "1.3.0", answer: .latest)) }
            case .updateNotice:
                shell(SampleBoard.busy)
                    .modifier(UpdateNotice(state: Self.newer, isHere: true, open: { _ in }, dismiss: {}))
            case .licenses: sheet { LicensesPage { _ in } }
            case .license: sheet { LicensePage(license: .icons) }
            case .pair: sheet { page(.nothing) }
            case .cameraRefused: sheet { page(.nothing, isCameraRefused: true) }
            case .offer: sheet { page(.nothing, offered: Self.target) }
            case .connecting: sheet { page(.running(Self.target, .connecting)) }
            case .compare: sheet { page(comparing { _ in }) }
            case .confirmed: sheet { page(comparing { $0.isConfirmed = true }) }
            case .localNetwork: sheet { page(.notAllowed(Self.target)) }
            case .failed: sheet { page(.failed(Self.target, .unreachable)) }
            case .paired: sheet { page(.paired(name: "Home")) }
            case .scan: sheet { ScanPage { _ in } }
            }
        }

        private static let newer = UpdateState(
            current: "1.3.0",
            release: Release(
                version: "1.4.0",
                notes: "Added\n\n• A list can show the machine first.\n• The board keeps the screen on.",
                link: "https://example.com/r"),
            isNews: true)

        private static let oldBoard: BoardState = {
            var state = SampleBoard.busy
            state.link = .trying(since: SampleBoard.now.adding(seconds: -1200), .noAnswer)
            state.dataAt = SampleBoard.now.adding(seconds: -1200)
            state.collector?.isOneOfSeveral = true
            return state
        }()

        static let firstViews = [ViewList.nowView("Now"), ViewList.byProjectView("By project")]

        /// Files of its own, gone at the next start.
        @MainActor
        func parts(_ state: BoardState) -> BoardParts { parts(SampleBoard(state)) }

        @MainActor
        func parts(_ board: SampleBoard) -> BoardParts {
            let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
            board.histories = { _, before in SampleBoard.history(before: before) }
            board.feeds = { query, before, limit in SampleBoard.feed(query, before: before, limit: limit) }
            let layouts = LayoutList(file: folder.appending(path: "layouts.json"))
            Self.setLayout(layouts)
            return BoardParts(
                board: board, views: ViewList(file: folder.appending(path: "views.json"), first: Self.firstViews),
                layouts: layouts, settings: AppSettings(file: folder.appending(path: "settings.json")))
        }

        @MainActor
        private func shell(_ state: BoardState, _ change: (BoardParts) -> Void = { _ in }) -> some View {
            let parts = parts(state)
            change(parts)
            return SampleShell(parts: parts)
        }

        @MainActor
        private func details(
            _ id: String, of collector: Fingerprint? = nil, _ change: (BoardParts) -> Void = { _ in }
        ) -> some View {
            shell(SampleBoard.busy) {
                change($0)
                $0.open(SessionTarget(id, of: collector ?? SampleBoard.home.fingerprint))
            }
        }

        /// With more of my views than fit beside each other.
        @MainActor
        private func views(_ open: (ViewDesk) -> Void) -> some View {
            shell(SampleBoard.busy) { parts in
                var mine = SessionListSettings()
                mine.group = [.machine, .project]
                mine.filter.status.exclude = [StatusKind.ended.rawValue]
                mine.filter.machine.include = ["laptop", "attic"]
                var none = SessionListSettings()
                none.filter.category.include = ["Someday"]
                let all = [
                    ("2", "What waits", SessionListSettings()), ("3", "Sessions of the last week", .init()),
                    ("4", "On the laptop", mine), ("5", "Someday", none),
                ]
                parts.viewDesk.change { views in
                    for (id, name, settings) in all {
                        views.add(SavedView(id: id, name: name, type: SavedView.sessions, settings: settings.json))
                    }
                    for type in ViewType.allCases where type != .sessions {
                        views.add(
                            SavedView(
                                id: type.rawValue, name: type.label, type: type.rawValue, settings: type.newSettings))
                    }
                }
                open(parts.viewDesk)
            }
        }

        /// With three columns.
        @MainActor
        private func board(_ state: BoardState, _ change: (BoardParts) -> Void = { _ in }) -> some View {
            shell(state) { parts in
                var mine = SessionListSettings()
                mine.group = [.machine]
                parts.viewDesk.change {
                    $0.add(SavedView(id: "2", name: "By machine", type: SavedView.sessions, settings: mine.json))
                }
                parts.changeBoard { $0.isOn = true }
                change(parts)
            }
        }

        /// The one view of that type.
        @MainActor
        private func view(
            _ type: ViewType, _ state: BoardState = SampleBoard.busy, _ change: (BoardParts) -> Void = { _ in }
        ) -> some View {
            shell(state) { parts in
                parts.viewDesk.change {
                    $0.add(
                        SavedView(id: type.rawValue, name: type.label, type: type.rawValue, settings: type.newSettings))
                }
                parts.look.view = type.rawValue
                change(parts)
            }
        }

        @MainActor
        private func counts(
            _ look: CountsLook, by group: [GroupLevel] = SessionCountsSettings().group, hasIcons: Bool = false
        ) -> some View {
            view(.counts) {
                $0.viewDesk.change { views in
                    views.change(ViewType.counts.rawValue) { (one: inout SessionCountsSettings) in
                        (one.look, one.group, one.groupIcons) = (look, group, hasIcons)
                    }
                }
            }
        }

        @MainActor
        private static func hoursName(_ parts: BoardParts) -> String {
            HoursView.name(parts.look, SampleBoard.home.fingerprint, ViewType.hours.rawValue)
        }

        /// Without the page around it, which begins with the first tab.
        @MainActor
        private func sessionsForm(_ start: FormTab) -> some View {
            form(.sessions) {
                SessionsForm(
                    state: $0, settings: .constant(SessionListSettings()), layouts: parts($0).layouts, start: start)
            }
        }

        @MainActor
        private func form(_ type: ViewType, @ViewBuilder _ content: (BoardState) -> some View) -> some View {
            sheet {
                content(SampleBoard.busy)
                    .navigationTitle(type.formTitle)
                    .navigationBarTitleDisplayMode(.inline)
            }
        }

        private static let ownLayout = "mine"

        /// With two of my own, and the page of this one or the question before it is deleted.
        @MainActor
        private func layouts(_ opened: String? = nil, leaving: String? = nil) -> some View {
            let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
            let list = LayoutList(file: folder.appending(path: "layouts.json"))
            let views = ViewList(file: folder.appending(path: "views.json"), first: Self.firstViews)
            list.change {
                $0.add(Self.ownLayout, name: "Beside the desk", look: Self.ownLook)
                $0.add("other", name: "On the train", look: SessionLook())
                ($0.rows.highlight, $0.rows.stripes) = (.stays, true)
            }
            views.change { views in
                for id in views.views.map(\.id) {
                    views.change(id) { (one: inout SessionListSettings) in one.layout = Self.ownLayout }
                }
                views.add(ViewList.byProjectView("Work"))
            }
            let desk = LayoutDesk(list, views: views) {}
            return sheet { LayoutsPage(desk: desk, opened: opened, leaving: leaving.flatMap { list.layouts[$0] }) }
        }

        private static let ownLook: SessionLook = {
            var look = SessionLook()
            look.status = .symbol
            look.account = .icon
            look.agent = .icon
            look.branches = .upTo3
            return look
        }()

        private static let changed = "claude:search"

        /// With a change that has begun, and maybe ended.
        @MainActor
        private func changing(
            _ change: SessionChange, _ answer: ChangeAnswer = .done,
            _ make: @escaping (SampleBoard) async -> Void = { _ in }
        ) -> some View {
            shell(SampleBoard.busy) { parts in
                guard let board = parts.board as? SampleBoard, let session = board.state.data.session(Self.changed)
                else {
                    return
                }
                board.changes = { _, _ in
                    await make(board)
                    return answer
                }
                parts.marks.change(session, change)
            }
        }

        /// The page that the menu of a session opens.
        @MainActor
        private func menu(
            _ kind: MenuPage.Kind, _ pill: PillOwner? = nil, of id: String = Self.changed
        ) -> some View {
            let parts = parts(SampleBoard.busy)
            if let session = parts.board.state.data.session(id) { parts.menu.open(kind, for: session) }
            return SampleMenu(parts: parts, pill: pill)
        }

        /// A session of the 600 every half second, which is far more than there ever are.
        @MainActor
        private static func keepChanging(_ parts: BoardParts) {
            guard let board = parts.board as? SampleBoard else { return }
            Task {
                for number in 0... {
                    try? await Task.sleep(for: .milliseconds(500))
                    let at = number % board.state.data.sessions.count
                    board.state.data.sessions[at].title = "Changed \(number)"
                }
            }
        }

        static var laptop: Fingerprint { several.all[1].fingerprint }

        private static let several: Collectors = {
            func one(_ name: String, _ host: String, _ ended: PairedCollector.Ended? = nil) -> PairedCollector {
                PairedCollector(
                    fingerprint: Fingerprint(publicKey: .init(name.utf8)), name: name,
                    addresses: [Address(host: host, port: usualPort)], token: Token(""), ended: ended)
            }
            let all = [
                one("Home", "192.0.2.10"), one("Laptop", "198.51.100.4"), one("Old desk", "192.0.2.7", .removed),
            ]
            return Collectors(all: all, shown: all[0], isLoaded: true)
        }()

        private func comparing(_ change: (inout PairingStep.Comparison) -> Void) -> PairingState {
            var comparison = PairingStep.Comparison(collectorName: "Home", number: "042317")
            change(&comparison)
            return .running(Self.target, .comparing(comparison))
        }

        @MainActor
        private func page(
            _ state: PairingState, offered: PairingTarget? = nil, isCameraRefused: Bool = false
        ) -> some View {
            PairPage(
                state: state, offered: offered, isCameraRefused: isCameraRefused, typed: .constant(TypedAddress()))
        }

        @MainActor
        private func sheet(@ViewBuilder _ content: () -> some View) -> some View {
            let page = NavigationStack {
                content().toolbar { ToolbarItem(placement: .cancellationAction) { Button("Close") {} } }
            }
            return shell(SampleBoard.connected).sheet(isPresented: .constant(true)) { page }
        }
    }

    /// With a text size that can be changed.
    private struct SampleCollectors: View {
        let collectors: Collectors
        let updates: String
        @State private var size: TextSize?

        var body: some View {
            CollectorsPage(
                collectors: collectors, permission: .allowed, textSize: size, setTextSize: { size = $0 }, updates: updates
            )
            .textSize(size)
        }
    }

    /// The page alone, as a pill is only opened from the page before it.
    private struct SampleMenu: View {
        @State var parts: BoardParts
        let pill: PillOwner?

        var body: some View {
            if let page = parts.menu.page {
                MenuSheet(page: page, parts: parts, pill: pill)
            }
        }
    }

    /// Keeps what it has when it is drawn again.
    private struct SampleShell: View {
        @State var parts: BoardParts

        var body: some View {
            Shell(
                parts: parts,
                actions: ShellActions(collectorName: { $0 == Sample.laptop ? "Laptop" : nil }))
        }
    }
#endif
