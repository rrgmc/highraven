import Meaning
import SwiftUI

/// What is in it side by side, on as many lines as it needs, each in the middle of its line.
struct Flow: Layout {
    var spacing = 6.0
    var lineSpacing = 4.0

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        lines(subviews, width: proposal.width ?? .infinity).size
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for line in lines(subviews, width: bounds.width).lines {
            for one in line.parts {
                subviews[one.index].place(
                    at: CGPoint(x: bounds.minX + one.x, y: bounds.minY + line.y + line.height / 2), anchor: .leading,
                    proposal: ProposedViewSize(width: one.size.width, height: one.size.height))
            }
        }
    }

    private struct Line {
        var y = 0.0
        var height = 0.0
        var width = 0.0
        var parts: [(index: Int, x: Double, size: CGSize)] = []
    }

    private func lines(_ subviews: Subviews, width: Double) -> (lines: [Line], size: CGSize) {
        var lines: [Line] = []
        var line = Line()
        for index in subviews.indices {
            var size = subviews[index].sizeThatFits(.unspecified)
            // One that is too long for a line of its own is cut.
            if size.width > width { size = subviews[index].sizeThatFits(ProposedViewSize(width: width, height: nil)) }
            // Less than a point is a number that lost its end.
            if !line.parts.isEmpty && line.width + spacing + size.width > width + 0.5 {
                lines.append(line)
                line = Line(y: line.y + line.height + lineSpacing)
            }
            let x = line.parts.isEmpty ? 0 : line.width + spacing
            line.parts.append((index, x, size))
            line.width = x + size.width
            line.height = max(line.height, size.height)
        }
        if !line.parts.isEmpty { lines.append(line) }
        return (lines, CGSize(width: lines.map(\.width).max() ?? 0, height: lines.last.map { $0.y + $0.height } ?? 0))
    }
}

/// One line of what has a `Part`, without what has no room (`SummaryPart.fitting`). The view that uses it has to
/// clip it.
struct SummaryLine: Layout {
    struct Part: LayoutValueKey {
        static let defaultValue = SummaryPart.over
    }

    private static let gap = 6.0

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let sizes = shown(subviews, width: proposal.width ?? .infinity).compactMap { $0 }
        let gaps = Self.gap * Double(max(0, sizes.count - 1))
        return CGSize(width: sizes.reduce(gaps) { $0 + $1.width }, height: sizes.map(\.height).max() ?? 0)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var x = bounds.minX
        for (one, size) in zip(subviews, shown(subviews, width: bounds.width)) {
            // One without a place would be drawn in the middle, so it is far outside, where it is clipped.
            let place = CGPoint(x: size == nil ? bounds.maxX + 10_000 : x, y: bounds.midY)
            one.place(at: place, anchor: .leading, proposal: size.map { ProposedViewSize($0) } ?? .unspecified)
            if let size { x += size.width + Self.gap }
        }
    }

    /// Nil for one that has no room.
    private func shown(_ subviews: Subviews, width: Double) -> [CGSize?] {
        let sizes = subviews.map { $0.sizeThatFits(.unspecified) }
        let parts = zip(subviews, sizes).map { (part: $0[Part.self], width: Double($1.width)) }
        return zip(sizes, SummaryPart.fitting(parts, gap: Self.gap, room: width)).map { $1 ? $0 : nil }
    }
}

/// The lines of a session's row. `place` is at the end of the first one, before the `age`, where all of it
/// fits there beside the `badges`, and else has a line of its own below the `text`. VoiceOver reads them in the
/// same order either way. With a `whole` first line, all others are below it, each on its own.
struct RowLines: Layout {
    enum Part: LayoutValueKey {
        case whole
        /// Before the badges and the title, and as high as them: no row is higher for it.
        case picture
        case badges
        case age
        case title
        case text
        case place
        case rest

        static let defaultValue: Part? = nil
    }

    private static let gap = 8.0
    private static let between = 4.0

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        drawn("row layout")
        let width = proposal.width ?? 320
        return CGSize(width: width, height: arranged(subviews, width: width).height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for one in arranged(subviews, width: bounds.width).parts {
            one.view.place(
                at: CGPoint(x: bounds.minX + one.at.x, y: bounds.minY + one.at.y),
                proposal: ProposedViewSize(one.size))
        }
    }

    private struct Placed {
        let view: LayoutSubview
        let at: CGPoint
        let size: CGSize
    }

    private func arranged(_ subviews: Subviews, width: Double) -> (parts: [Placed], height: Double) {
        func view(_ part: Part) -> LayoutSubview? { subviews.first { $0[Part.self] == part } }
        func size(_ view: LayoutSubview?, in width: CGFloat?) -> CGSize {
            view?.sizeThatFits(ProposedViewSize(width: width, height: nil)) ?? .zero
        }
        var parts: [Placed] = []
        func put(_ part: Part, x: Double, y: Double, _ size: CGSize) {
            if let view = view(part) { parts.append(Placed(view: view, at: CGPoint(x: x, y: y), size: size)) }
        }
        /// One that says nothing has no height, and leaves no gap.
        func putBelow(
            _ first: Double, _ lines: [Part], under picture: Double = 0
        ) -> (parts: [Placed], height: Double) {
            var y = first
            for part in lines {
                let size = size(view(part), in: width)
                if size.height > 0 { y = max(y, picture) + Self.between }
                put(part, x: 0, y: y, size)
                y += size.height
            }
            return (parts, y)
        }
        if let whole = view(.whole) {
            let first = size(whole, in: width)
            put(.whole, x: 0, y: 0, first)
            return putBelow(first.height, [.badges, .text, .rest])
        }

        let picture = size(view(.picture), in: nil)
        let inset = picture.width > 0 ? picture.width + 10 : 0
        let head = max(0, width - inset)
        put(.picture, x: 0, y: 0, picture)
        let age = size(view(.age), in: nil)
        let forAge = age.width > 0 ? age.width + Self.gap : 0
        let place = size(view(.place), in: nil)
        let wanted = size(view(.badges), in: nil).width
        let isBeside = place.width > 0 && wanted + Self.gap + place.width + forAge <= head
        let badges = size(view(.badges), in: max(0, head - forAge - (isBeside ? place.width + Self.gap : 0)))
        let first = max(badges.height, age.height, isBeside ? place.height : 0)

        func putFirst(_ part: Part, x: Double, _ size: CGSize) { put(part, x: x, y: (first - size.height) / 2, size) }
        putFirst(.badges, x: inset, badges)
        putFirst(.age, x: width - age.width, age)
        if isBeside { putFirst(.place, x: width - forAge - place.width, place) }
        let title = size(view(.title), in: head)
        put(.title, x: inset, y: first + Self.between, title)
        // The others begin under the picture, and have the whole width.
        return putBelow(
            first + Self.between + title.height, isBeside ? [.text, .rest] : [.text, .place, .rest],
            under: picture.height)
    }
}
