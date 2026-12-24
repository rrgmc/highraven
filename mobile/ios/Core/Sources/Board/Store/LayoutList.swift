import Foundation
import Meaning
import Observation

/// This device's session layouts, in one file beside the views (docs/milestones.md, M24). A change counts at
/// once, in every view that uses the layout. A file that is damaged, or that a newer version made, is not
/// written over, and the lists then look as in Full.
@MainActor
@Observable
public final class LayoutList {
    private static let version = 1

    public private(set) var layouts = SessionLayouts()

    @ObservationIgnored private var file: KeptFile
    var isStored: Bool { file.isThere }

    public init(file: URL) { self.file = KeptFile(file) }

    /// Once, before anything shows.
    public func load() {
        let found = file.read(version: Self.version) {
            $0.integer("version") <= Self.version && $0.hasObjects("layouts")
        }
        if case .json(let json) = found { layouts = SessionLayouts(json: json) }
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(_ how: (inout SessionLayouts) -> Void) -> Bool {
        how(&layouts)
        // The damaged file was made after the views had their layouts, so what they chose since then stays.
        if file.isDamaged { layouts.isConverted = true }
        return file.write(layouts.json)
    }

    /// Gives the views their layouts, once: see `convertLooks`. Nothing happens when one of the two files is
    /// damaged or of a newer version. An app that ends between two of the writes goes on at its next start.
    func convert(_ views: ViewList, inAll symbols: SymbolLook) {
        if layouts.isConverted || !file.isGood || !views.areOurs { return }
        var (changed, made) = (views.views, layouts)
        convertLooks(&changed, &made, inAll: symbols)
        // The layouts first, so that no stored view names one that is not there.
        guard change({ $0 = made }), views.change({ $0 = changed }) else { return }
        change { $0.isConverted = true }
    }
}

/// Reads what the user has chosen for this device, once, before anything shows. `also` is as in
/// `ViewList.load`: with it, and without any file, the installation is new and has nothing to convert.
@MainActor
public func loadChoices(_ settings: AppSettings, _ layouts: LayoutList, _ views: ViewList, also: SavedView?) {
    let isNew = also != nil && !settings.isStored && !layouts.isStored && !views.isStored
    settings.load()
    layouts.load()
    // Before the views are written, or a start after an interrupted one would convert them.
    if isNew { layouts.change { $0.isConverted = true } }
    views.load(also: also)
    layouts.convert(views, inAll: settings.symbols)
}
