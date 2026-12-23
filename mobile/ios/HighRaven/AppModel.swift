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

        var id: Self { self }
    }

    let collectors: CollectorList
    let board: LiveBoard
    let pairing: PairingDesk
    /// What the screens of the board share.
    @ObservationIgnored private(set) lazy var parts = makeParts()
    /// Where the app keeps its files.
    @ObservationIgnored private let folder: URL
    /// Nil while the app is in front.
    @ObservationIgnored private var leftAt: Instant?

    var sheet: Sheet?
    /// From a link that another app opened. Nothing happens before a yes to it.
    var offered: PairingTarget?
    /// To say once.
    var message: String?

    init() {
        let folder = (try? storageFolder()) ?? .applicationSupportDirectory
        self.folder = folder
        let collectors = CollectorList(file: folder.appending(path: "collectors.json"), tokens: Keychain())
        collectors.load()
        self.collectors = collectors
        let copies = LastCopies(folder: folder.appending(path: "copies")) { collectors.state[$0] != nil }
        board = LiveBoard(collectors: collectors, copies: copies)
        // The system gives apps only "iPad" or "iPhone" for the name that a person gave the device.
        pairing = PairingDesk(collectors: collectors) { UIDevice.current.name }
        comeBack()
    }

    private func makeParts() -> BoardParts {
        let views = ViewList(file: folder.appending(path: "views.json"), firstName: "By project")
        views.load()
        let settings = AppSettings(file: folder.appending(path: "settings.json"))
        settings.load()
        return BoardParts(board: board, views: views, settings: settings) { [weak self] in self?.message = $0 }
    }

    private var lastLook: URL { folder.appending(path: "look.json") }

    /// To where one was, when the system ended the app meanwhile.
    private func comeBack() {
        guard let last = LastLook(file: lastLook) else { return }
        parts.look.view = last.view
        guard last.isRecent(.now) else { return }
        parts.look.place = last.place
        if let session = last.session { parts.open(session) }
    }

    /// Opens a session's details, as a tap on a notice does. It can be one of another collector, which the
    /// details then offer to show. The way back from them leads to Now.
    func open(_ session: SessionTarget) {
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
            board.setLookedAt(true)
            board.tryNow()
            pairing.becameActive()
        case .background: leave()
        default: break
        }
    }

    /// The system stops the app soon, but lets it end what it has begun.
    private func leave() {
        let now = Instant.now
        leftAt = now
        LastLook(at: now, place: parts.look.place, view: parts.look.view, session: parts.desk.open?.target)
            .write(to: lastLook)
        let application = UIApplication.shared
        var id = UIBackgroundTaskIdentifier.invalid
        func end() {
            application.endBackgroundTask(id)
            id = .invalid
        }
        id = application.beginBackgroundTask(expirationHandler: end)
        board.setLookedAt(false)
        Task {
            await board.settle()
            end()
        }
    }

    func open(_ link: URL) {
        switch OpenedLink(link.absoluteString) {
        case .pair(let target):
            // One that runs is not disturbed.
            if case .running = pairing.state { return }
            pairing.close()
            offered = target
            sheet = .pair
        case .otherVersion: message = CodeScan.Hint.otherVersion.words
        case .nothing: break
        }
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
        if sheet == nil { endPairing() }
    }

    /// Ends one that runs, and forgets how the last one ended.
    func endPairing() {
        offered = nil
        pairing.close()
    }
}
