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

    var sheet: Sheet?
    /// From a link that another app opened. Nothing happens before a yes to it.
    var offered: PairingTarget?
    /// To say once.
    var message: String?

    init() {
        let folder = (try? storageFolder()) ?? .applicationSupportDirectory
        let collectors = CollectorList(file: folder.appending(path: "collectors.json"), tokens: Keychain())
        collectors.load()
        self.collectors = collectors
        let copies = LastCopies(folder: folder.appending(path: "copies")) { collectors.state[$0] != nil }
        board = LiveBoard(collectors: collectors, copies: copies)
        // The system gives apps only "iPad" or "iPhone" for the name that a person gave the device.
        pairing = PairingDesk(collectors: collectors) { UIDevice.current.name }
    }

    func followTheNetwork() async {
        for await _ in NetworkPath.changes() { board.networkChanged() }
    }

    /// A question of the system makes the app inactive and then active again, and so does a look at
    /// the notifications. Neither ends the connection.
    func phaseChanged(to phase: ScenePhase) {
        switch phase {
        case .active:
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
