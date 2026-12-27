import Foundation
import Meaning
import Observation

/// This device's session layouts, and how the rows of all lists look, in one file beside the views
/// (docs/milestones.md, M24). A change counts at once, in every view that it is about. A file that is damaged,
/// or that a newer version made, is not written over, and the lists then look as in Full.
@MainActor
@Observable
public final class LayoutList {
    private static let version = 1

    public private(set) var layouts = SessionLayouts()

    @ObservationIgnored private var file: KeptFile

    public init(file: URL) { self.file = KeptFile(file) }

    /// Once, before anything shows.
    public func load() {
        let found = file.read(version: Self.version) {
            $0.integer("version") <= Self.version && $0.hasObjects("layouts")
        }
        if let found { layouts = SessionLayouts(json: found) }
    }

    /// False when it could not be written: it stays for as long as the app runs.
    @discardableResult
    public func change(_ how: (inout SessionLayouts) -> Void) -> Bool {
        how(&layouts)
        return file.write(layouts.json)
    }
}
