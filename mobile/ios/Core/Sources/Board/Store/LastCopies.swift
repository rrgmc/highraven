import Foundation
import Meaning

/// All that a collector has said of its board.
public struct BoardData: Hashable, Sendable {
    public var sessions: [Session]
    public var categories: Categories
    /// The last active first.
    public var accounts: [Account]
    /// What the collector cannot ask GitHub and GitLab now.
    public var forgeTroubles: [ForgeTrouble]
    /// The archived ones, which are not in `sessions`. Nil while they are not loaded: they are many,
    /// so they are only asked for while something shows them, and are never on disk.
    public var archived: [Session]?
    /// How pills look. Nil for a collector that is too old for them.
    public var looks: PillLooks?
    /// The levels and the switches that a session can have. None from a collector that is too old for them.
    public var attention: AttentionChoices

    public init(
        sessions: [Session] = [], categories: Categories = Categories(), accounts: [Account] = [],
        forgeTroubles: [ForgeTrouble] = [], archived: [Session]? = nil, looks: PillLooks? = nil,
        attention: AttentionChoices = AttentionChoices()
    ) {
        self.sessions = sessions
        self.categories = categories
        self.accounts = accounts
        self.forgeTroubles = forgeTroubles
        self.archived = archived
        self.looks = looks
        self.attention = attention
    }

    /// Also an archived one, while those are loaded.
    public func session(_ id: String) -> Session? {
        sessions.first { $0.id == id } ?? archived?.first { $0.id == id }
    }
}

/// What showed last, of one collector.
public struct LastCopy: Hashable, Sendable {
    /// When it was known to be true.
    public var at: Instant
    public var data: BoardData

    public init(at: Instant, data: BoardData) {
        self.at = at
        self.data = data
    }
}

/// The last copy of each collector's board, a file each. They hold titles, questions and summaries,
/// so they are in the app's own storage alone, and go when their collector does.
public actor LastCopies {
    // It can be written just after the device was locked, and is read only while it is unlocked.
    #if os(macOS)
        // Only the tests run there, also while the Mac's screen is locked.
        private static let protection: Data.WritingOptions = []
    #else
        private static let protection = Data.WritingOptions.completeFileProtectionUnlessOpen
    #endif

    private let folder: URL
    /// Whether this device still has that collector.
    private let isPaired: @MainActor @Sendable (Fingerprint) -> Bool

    public init(folder: URL, isPaired: @escaping @MainActor @Sendable (Fingerprint) -> Bool) {
        self.folder = folder
        self.isPaired = isPaired
    }

    func read(_ fingerprint: Fingerprint) -> LastCopy? {
        guard case .text(let text) = StoredText(file(of: fingerprint)), let json = jsonObject(of: text),
            let at = json.time("at")
        else { return nil }
        return LastCopy(
            at: at,
            data: BoardData(
                sessions: Session.list(from: json), categories: Categories(json: json.object("categories")),
                accounts: Account.list(from: json), forgeTroubles: ForgeTrouble.list(from: json),
                looks: json["looks"] == nil ? nil : PillLooks(json: json),
                // None in a copy that is older than they are.
                attention: AttentionChoices(json: json.object("attention"))))
    }

    /// Leaves nothing of a collector that has left the list meanwhile.
    func write(_ copy: LastCopy, of fingerprint: Fingerprint) async {
        let file = file(of: fingerprint)
        // On a full disk the older copy stays.
        try? writeWhole(file, copy.json.jsonText, Self.protection)
        // Asked after it is written: one that leaves the list later than this is swept.
        if await !isPaired(fingerprint) { try? FileManager.default.removeItem(at: file) }
    }

    /// Deletes those of every collector that this device has no more.
    func sweep() async {
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
        for file in files {
            if let fingerprint = Fingerprint(text: file.deletingPathExtension().lastPathComponent),
                await isPaired(fingerprint)
            {
                continue
            }
            try? FileManager.default.removeItem(at: file)
        }
    }

    private func file(of fingerprint: Fingerprint) -> URL { folder.appending(path: "\(fingerprint.text).json") }
}

// With the keys of the collector's own answers, so that the same functions read it.
extension LastCopy {
    fileprivate var json: JSONObject {
        var json: JSONObject = [
            "at": .text(at.text),
            "sessions": .list(data.sessions.map { .object($0.json) }),
            "categories": .object(data.categories.json),
            "accounts": .list(data.accounts.map { .object($0.json) }),
            "troubles": .list(data.forgeTroubles.map { .object($0.json) }),
            "attention": .object(data.attention.json),
        ]
        if let looks = data.looks { json.merge(looks.json) { $1 } }
        return json
    }
}

extension Categories {
    fileprivate var json: JSONObject {
        [
            "categories": .list(
                categories.map {
                    .object(["id": .integer($0.id), "name": .text($0.name), "colour": .text($0.colour)])
                }),
            "projects": .object(projects.mapValues(JSON.integer)),
        ]
    }
}

extension Account {
    fileprivate var json: JSONObject {
        [
            "id": .text(id), "agent": .text(agent), "name": .text(name),
            "places": .list(places.map { .object(["machine": .text($0.machine), "place": .text($0.place)]) }),
        ]
    }
}

extension ForgeTrouble {
    fileprivate var json: JSONObject {
        var json: JSONObject = [
            "host": .text(host), "kind": .text(kind), "trouble": .text(trouble), "owners": .list(owners.map(JSON.text)),
        ]
        json["until"] = until.map { .text($0.text) }
        return json
    }
}
