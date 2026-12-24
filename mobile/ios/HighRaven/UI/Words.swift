import Board
import Foundation
import Meaning

// What the screens say of the connection and of pairing. The texts are those of the Android app,
// except where the system differs.

/// Where a person allows the local network. The system asks once, and never again after a no.
let localNetworkPlace = "Settings > Privacy & Security > Local Network"
let noticesPlace = "Settings > Notifications > High Raven"
let cameraPlace = "Settings > Privacy & Security > Camera"

extension LinkState {
    /// What stands between the board and the collector. Nil while nothing does.
    func words(for name: String, now: Instant, in zone: TimeZone) -> String? {
        switch self {
        case .connected, .closed: nil
        case .paused(let since):
            "Paused since \(Texts.moment(since, now: now, in: zone)). "
                + "No updates and no notifications come until you resume."
        case .trying(_, nil): "Connecting to \(name)…"
        case .trying(let since, .noAnswer): "\(name) has not answered since \(Texts.moment(since, now: now, in: zone))."
        case .trying(_, .wrongKey):
            "Something else answers where \(name) was. If it has a new address, scan its code again."
        case .trying(_, .notAllowed):
            "High Raven may not reach your local network, so it cannot ask \(name). "
                + "To allow it, turn on High Raven in \(localNetworkPlace)."
        case .trying(_, .othersOff): "\(name) takes no other devices for now. High Raven goes on trying."
        case .trying(_, .otherVersion): "\(name) and this app speak different versions. Update the older one."
        case .trying(_, .refused): "\(name) answers, but not with its sessions. High Raven goes on trying."
        case .removed: "This device was removed from \(name). Pair again to see its sessions."
        case .moved(let primary?): "\(primary.name) is the primary now, in place of \(name). Pair with it to go on."
        case .moved(nil): "Another collector took the place of \(name). Pair with it to go on."
        case .tokenLost: "This device cannot read its token for \(name) any more. Pair again to see its sessions."
        }
    }
}

extension PairingFailure {
    /// What went wrong and what to do about it, for a person who does not know the messages.
    func words(for target: PairingTarget) -> String {
        switch self {
        case .unreachable:
            // By name, a refused local network looks like this too.
            "No collector answers at \(target.addresses.text). Look that both are on the same network, and that the "
                + "collector listens to other computers. High Raven also has to be on in \(localNetworkPlace)."
        case .notAllowed: "High Raven may not reach your local network. Turn it on in \(localNetworkPlace)."
        case .wrongKey:
            "What answers at \(target.addresses.text) has another key than the code says, so nothing was sent to it. "
                + "Show the code again on the computer, and scan that one."
        case .notACollector: "Something answers there, but it is no collector. Check the address and the port."
        case .notOpen:
            "The collector is not open for pairing. Choose Pair a Machine… there, then try again within five minutes."
        case .busy: "The collector is pairing another device now. Try again when that is done."
        case .collectorTooOld: "The collector is older than this app. Update the collector."
        case .appTooOld: "The collector is newer than this app. Update High Raven on this device."
        case .doesNotKnowPhones:
            "This collector is too old for phones and tablets. Update it, then pair again. It has already forgotten "
                + "this device."
        case .doesNotKnowPhonesAndLists:
            "This collector is too old for phones and tablets. Remove this device there under Paired Machines…, "
                + "update it, then pair again."
        case .refused: "The request was refused on the computer."
        case .expired: "Nobody said yes in time. Open pairing again on the computer, then try again."
        case .numbersDiffer:
            "You said that the numbers differ, so nothing was paired. Something between the two may have answered in "
                + "the collector’s place. Try again only on a network that you trust."
        case .over: "The collector has ended this pairing. Try again, and leave this app open until it is done."
        case .notStoredThere: "The collector could not store this device. Its log says why."
        case .notStoredHere:
            "This device could not store what it needs, so it was not paired. Look that it has space left."
        case .failed:
            "The collector gave an answer that this app does not understand. Update both, then try again."
        }
    }
}

extension NoticePermission {
    /// Of the line that leads to the page of the notifications.
    var words: String {
        switch self {
        case .allowed: "While High Raven is open"
        case .canAsk: "Not allowed yet"
        case .refused: "Not allowed"
        }
    }
}

extension CodeScan.Hint {
    var words: String {
        switch self {
        case .notALink: "This is not the code of a collector."
        case .otherVersion: "This code is of a newer collector. Update High Raven on this device."
        }
    }
}
