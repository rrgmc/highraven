import Foundation

/// How the rows of all session lists look, whatever their layout (docs/design.md, "The rows of all lists"). The
/// keys and values are those of the desktop, and the first ones are for a small screen. What this version does
/// not know shows as at first, and is written back.
public struct RowsLook: Hashable, Sendable {
    /// Of the session of each group that was active last.
    public enum HighlightShown: String, CaseIterable, Sendable {
        case off
        /// Some seconds after its last activity: see `Highlight`.
        case fades
        case stays
    }

    public enum Spacing: String, CaseIterable, Sendable {
        case tight, medium, wide
    }

    public var highlight = HighlightShown.off
    public var spacing = Spacing.tight
    /// Every other row a little darker.
    public var stripes = false
    /// A color at the beginning of what needs me.
    public var edges = true

    public init() {}

    public init(json: JSONObject) {
        highlight = json.named("highlight") ?? highlight
        spacing = json.named("spacing") ?? spacing
        stripes = json.flagOrNil("stripes") ?? stripes
        edges = json.flagOrNil("edges") ?? edges
    }

    /// Every choice.
    public var json: JSONObject {
        [
            "highlight": .text(highlight.rawValue), "spacing": .text(spacing.rawValue), "stripes": .bool(stripes),
            "edges": .bool(edges),
        ]
    }

    /// Over what was read. A choice that is still the same stays as it was written there.
    public func json(over stored: JSONObject) -> JSONObject {
        json.over(stored, readAs: RowsLook(json: stored).json)
    }
}
