import Board
import Meaning
import Observation
import SwiftUI
import UIKit

/// The app's one of each, and what the screens do with them.
@MainActor
@Observable
final class AppModel {
    /// What is open over the board.
    enum Sheet: String, Identifiable {
        case collectors
        case pair
        case scan
        /// Whether notifications may come, once after the first pairing.
        case offerNotices

        var id: Self { self }
    }

    let collectors: CollectorList
    let board: LiveBoard
    let pairing: PairingDesk
    let notices: Notices
    let updates: Updates
    /// What the screens of the board share.
    @ObservationIgnored private(set) lazy var parts = makeParts()
    /// Where the app keeps its files.
    @ObservationIgnored private let folder: URL
    /// Tells the collector that the user opened a session.
    @ObservationIgnored private let tellOpened: @MainActor (SessionTarget) async -> Void
    /// Nil while the app is in front.
    @ObservationIgnored var leftAt: Instant?
    /// Since a sheet was opened.
    @ObservationIgnored private var hasPaired = false
    /// To say once the sheet has closed. Said before, it would go with the sheet.
    @ObservationIgnored private var lastWords: String?

    var sheet: Sheet?
    /// From a link that another app opened. Nothing happens before a yes to it.
    var offered: PairingTarget?
    /// To say once.
    var message: String?

    /// `updates` and `tellOpened` only in a test.
    init(updates: Updates? = nil, tellOpened: (@MainActor (SessionTarget) async -> Void)? = nil) {
        let folder = Self.storage
        self.folder = folder
        let collectors = CollectorList.stored()
        self.collectors = collectors
        self.tellOpened = tellOpened ?? { await collectors.tellOpened($0) }
        let copies = LastCopies(folder: folder.appending(path: "copies")) { collectors.state.mayKeep($0) }
        board = LiveBoard(collectors: collectors, copies: copies)
        // The system gives apps only "iPad" or "iPhone" for the name that a person gave the device.
        pairing = PairingDesk(collectors: collectors) { UIDevice.current.name }
        notices = Notices(board: board, collectors: collectors, file: folder.appending(path: "notices.json"))
        self.updates = updates ?? Updates(file: folder.appending(path: "updates.json"), current: Self.version)
        comeBack()
    }

    fileprivate static var storage: URL { (try? storageFolder()) ?? .applicationSupportDirectory }

    /// The scheme says so for its tests, which start the app too and never ask the network. Without a version
    /// the app does not ask by itself.
    private static var version: String {
        if ProcessInfo.processInfo.environment["HIGHRAVEN_NO_SYSTEM"] != nil { return Updates.unversioned }
        return Bundle.main.object(forInfoDictionaryKey: "HighRavenVersion") as? String ?? Updates.unversioned
    }

    private func makeParts() -> BoardParts {
        let views = ViewList(
            file: folder.appending(path: "views.json"),
            first: [
                ViewList.nowView("Now"), ViewList.byProjectView("By project"),
                ViewList.activityView(ViewType.activity.label),
            ])
        let layouts = LayoutList(file: folder.appending(path: "layouts.json"))
        let settings = AppSettings(file: folder.appending(path: "settings.json"))
        settings.load()
        layouts.load()
        // Whoever left the app once has this file.
        views.load(wasUsed: FileManager.default.fileExists(atPath: lastLook.path))
        return BoardParts(
            board: board, views: views, layouts: layouts, settings: settings,
            say: { [weak self] in self?.message = $0 },
            // The session then counts as seen, also without a notice, and the other devices need no notification
            // of it any more.
            opened: { [tellOpened] target in
                UIApplication.shared.finish { await tellOpened(target) }
            })
    }

    private var lastLook: URL { folder.appending(path: "look.json") }

    /// To the view where one was, however long ago, and to the session when the system ended the app meanwhile.
    private func comeBack() {
        guard let last = LastLook(file: lastLook) else { return }
        parts.look.view = last.view
        if last.isRecent(.now), let session = last.session { parts.show(session) }
    }

    /// Opens a session's details, as a tap on a notice does. It can be one of another collector, which the
    /// details then offer to show. The way back from them leads to the view where one was.
    func open(_ session: SessionTarget) {
        // It can come just before the app is in front, which then must not begin anew.
        leftAt = nil
        endPairing()
        sheet = nil
        parts.look.reset()
        parts.open(session)
    }

    func followTheNetwork() async {
        for await _ in NetworkPath.changes() { board.networkChanged() }
    }

    /// A question of the system makes the app inactive and then active again, and so does a look at
    /// the notifications. Neither ends the connection.
    func phaseChanged(to phase: ScenePhase) {
        switch phase {
        case .active:
            if let leftAt, !LastLook.isRecent(leftAt, now: .now) {
                parts.look.reset()
                parts.desk.close()
            }
            leftAt = nil
            collectors.readWhatIsMissing()
            let pausedSince = parts.settings.pausedSince
            board.setPaused(since: pausedSince)
            board.setLookedAt(true)
            board.tryNow()
            pairing.becameActive()
            Task { await notices.look() }
            if pausedSince == nil { Task { await updates.appOpened() } }
        case .background: leave()
        default: break
        }
    }

    /// Everything that the app does by itself, until the user resumes it.
    func pause(_ pauses: Bool) {
        let since: Instant? = pauses ? .now : nil
        if !parts.settings.change(pausedSince: since) {
            message = "This could not be stored on this device. It lasts until the app ends."
        }
        board.setPaused(since: since)
    }

    func setTextSize(_ size: TextSize?) {
        if !parts.settings.change(textSize: size) {
            message = "This could not be stored on this device. It lasts until the app ends."
        }
    }

    /// The system stops the app soon, but lets it end what it has begun.
    private func leave() {
        let now = Instant.now
        leftAt = now
        LastLook(at: now, view: parts.look.view, session: parts.desk.open?.target).write(to: lastLook)
        board.setLookedAt(false)
        UIApplication.shared.finish { [board] in await board.settle() }
    }

    func open(_ link: URL) {
        switch OpenedLink(link.absoluteString) {
        case .pair(let target):
            // One that runs is not disturbed.
            if case .running = pairing.state { return }
            pairing.close()
            offered = target
            sheet = .pair
        case .session(let sessionId): openLinked(sessionId)
        case .otherVersion: message = CodeScan.Hint.otherVersion.words
        case .nothing: break
        }
    }

    /// Any app and any web page can ask for this, so it opens the details and does nothing else. The link
    /// names no collector, so it is one of the collector that shows.
    private func openLinked(_ sessionId: String) {
        if case .running = pairing.state { return }
        let list = collectors.state
        if list.isLoaded && list.shown == nil {
            message = "The link leads to a session, and this device is not paired with a collector yet."
        } else {
            open(SessionTarget(sessionId, of: list.shown?.fingerprint))
        }
    }

    /// So that a notice about an update has a place.
    var showsOnlyTheBoard: Bool { sheet == nil && message == nil && !parts.hasPage }

    /// In the browser, which has the file to sign.
    func openPage(of release: Release) { parts.links.open(.web, release.link) }

    func followNotices() async {
        notices.follow { [weak self] in self?.open($0) }
        await notices.look()
    }

    /// The system's question, after the app's own words for it.
    func askForNotices() async {
        await notices.ask()
        noticesAnswered()
    }

    /// With a yes or a no, or without an answer.
    func noticesAnswered() {
        if notices.permission != .allowed {
            lastWords = "You can allow notifications later, under Collectors > Notifications."
        }
        sheet = nil
    }

    func remove(_ collector: PairedCollector) {
        Task {
            switch await collectors.forget(collector.fingerprint) {
            case .done: break
            case .notTold:
                message =
                    "\(collector.name) did not answer. It lists this device until you remove it there, "
                    + "under Paired Machines…."
            case .notStored:
                message =
                    "\(collector.name) could not be removed, as this device could not store the change. "
                    + "Look that it has space left."
            }
        }
    }

    /// Also called when another sheet takes the place of one, as a link does. That one needs what is offered.
    func sheetClosed() {
        if sheet != nil { return }
        endPairing()
        if let lastWords { message = lastWords }
        lastWords = nil
        if hasPaired && notices.mayOffer(notices.permission) {
            notices.setOffered()
            sheet = .offerNotices
        }
        hasPaired = false
    }

    /// Ends one that runs, and forgets how the last one ended.
    func endPairing() {
        if case .paired = pairing.state { hasPaired = true }
        offered = nil
        pairing.close()
    }
}

extension CollectorList {
    /// As they are on the disk.
    static func stored() -> CollectorList {
        let list = CollectorList(file: AppModel.storage.appending(path: "collectors.json"), tokens: Keychain())
        list.load()
        return list
    }
}

extension UIApplication {
    /// Goes on with this for some seconds when the user leaves the app meanwhile.
    func finish(_ work: @escaping @MainActor () async -> Void) {
        var id = UIBackgroundTaskIdentifier.invalid
        func end() {
            endBackgroundTask(id)
            id = .invalid
        }
        id = beginBackgroundTask(expirationHandler: end)
        Task {
            await work()
            end()
        }
    }
}
