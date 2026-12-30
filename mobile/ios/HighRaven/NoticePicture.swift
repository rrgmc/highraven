import CoreText
import Meaning
import SwiftUI
import UIKit

/// The square picture beside the text of a notification: the notice's project, with its status as a badge at a
/// corner. The project has the icon chosen for its pill, or its initials. The same as on the desktop, with the
/// same measures (src/ui/rows/NoticePicture.cpp).
@MainActor
struct NoticePicture {
    /// In pixels. The system shows it small beside the text, and large when the user opens the notification.
    static let side = 256.0

    private static let round = 0.22  // of a tile's side
    private static let project = CGRect(x: 4, y: 4, width: 216, height: 216)
    /// It covers a corner of the project.
    private static let badge = CGRect(x: 164, y: 164, width: 84, height: 84)
    private static let gap = 8.0  // around the badge

    /// What the badge of a status has: a letter, or an icon of the set.
    private struct Sign {
        var color: RGB
        var letter = ""
        var icon = ""
        var isGuess = false
    }

    private static func sign(of kind: String, reason: String) -> Sign {
        let attention = RGB(0xd97706)
        let bad = RGB(0xdc2626)
        let good = RGB(0x16a34a)
        let merged = RGB(0x9333ea)
        return switch kind {
        case "needs_input" where reason == Needs.approvalReason: Sign(color: attention, icon: "lucide:lock")
        case "needs_input": Sign(color: attention, letter: "?")
        case "may_need_input": Sign(color: attention, letter: "?", isGuess: true)
        case "stuck": Sign(color: attention, icon: "lucide:hourglass")
        case "error": Sign(color: bad, letter: "!")
        case "ci_failed": Sign(color: bad, icon: "lucide:x")
        case "pr_blocked": Sign(color: bad, icon: "lucide:minus")
        case "ready_to_merge": Sign(color: good, icon: "lucide:git-pull-request")
        case "turn_finished": Sign(color: good, icon: "lucide:check")
        case "pr_merged": Sign(color: merged, icon: "lucide:git-merge")
        case "all_merged": Sign(color: merged, icon: "lucide:check-check")
        case "tag_passed": Sign(color: good, icon: "lucide:tag")
        case "pushed": Sign(color: merged, icon: "lucide:arrow-up-to-line")
        case "not_landed": Sign(color: RGB(0xa16207), icon: "lucide:arrow-up")
        default: Sign(color: RGB(0x787880), letter: "i")  // one that this version does not know
        }
    }

    /// The icon set has to be read before (`PillIcons.read`).
    static func draw(_ notice: Notice, looks: PillLooks) -> UIImage {
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        format.opaque = false
        let whole = CGRect(x: 0, y: 0, width: side, height: side)
        return UIGraphicsImageRenderer(size: whole.size, format: format).image { context in
            let canvas = Canvas(context: context.cgContext)
            let sign = sign(of: notice.kind, reason: notice.reason)
            if notice.project.isEmpty { return canvas.draw(sign, in: whole.middle(0.94)) }
            canvas.draw(project: notice.project, looks: looks)
            // A gap between the two, through which the notification shows.
            context.cgContext.setBlendMode(.clear)
            canvas.tile(badge.insetBy(dx: -gap, dy: -gap), RGB(0))
            context.cgContext.setBlendMode(.normal)
            canvas.draw(sign, in: badge)
        }
    }

    @MainActor
    private struct Canvas {
        let context: CGContext
        private let white = RGB(0xffffff)

        init(context: CGContext) { self.context = context }

        func draw(project name: String, looks: PillLooks) {
            let look = looks.look(of: "project", name)
            if let image = PillIcons.shared.picture(looks.image(of: look.icon)) {
                // It has its own shape, and only loses its corners where it fills the square.
                context.saveGState()
                context.addPath(rounded(project))
                context.clip()
                image.draw(in: project)
                context.restoreGState()
                return
            }
            let chosen = PillIcons.shared.icon(look.icon)
            // A logo has its own color for the tile, as its app's icon mostly has.
            let own = chosen.flatMap { RGB(text: "#" + $0.icon.color) }
            let color = own ?? RGB(text: ProjectSign.color(of: name)) ?? RGB(0)
            let ink = color.isPale ? RGB(0) : white
            tile(project, color)
            // Up and to the left, away from the badge.
            if let chosen {
                draw(chosen.drawn, in: CGRect(x: 30, y: 26, width: 136, height: 136), ink)
            } else {
                draw(ProjectSign.initials(of: name), in: CGRect(x: 26, y: 36, width: 156, height: 80), ink)
            }
        }

        func draw(_ sign: Sign, in place: CGRect) {
            tile(place, sign.color)
            if sign.isGuess { tile(place.middle(0.82), white) }
            let ink = sign.isGuess ? sign.color : white
            if let icon = PillIcons.shared.icon(sign.icon) {
                draw(icon.drawn, in: place.middle(0.74), ink)
            } else {
                draw(sign.letter, in: place.middle(0.56), ink)
            }
        }

        func tile(_ place: CGRect, _ color: RGB) {
            context.setFillColor(UIColor(Color(color)).cgColor)
            context.addPath(rounded(place))
            context.fillPath()
        }

        private func rounded(_ place: CGRect) -> CGPath {
            let corner = place.width * round
            return CGPath(roundedRect: place, cornerWidth: corner, cornerHeight: corner, transform: nil)
        }

        private func draw(_ icon: DrawnIcon, in place: CGRect, _ color: RGB) {
            icon.draw(in: context, place, UIColor(Color(color)).cgColor)
        }

        /// By its own outline, so that it stands in the middle whatever the font leaves around it.
        private func draw(_ text: String, in place: CGRect, _ color: RGB) {
            let font = UIFont.systemFont(ofSize: 100, weight: .bold)
            let line = CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: [.font: font]))
            let path = CGMutablePath()
            for run in CTLineGetGlyphRuns(line) as? [CTRun] ?? [] {
                let count = CTRunGetGlyphCount(run)
                var glyphs = [CGGlyph](repeating: 0, count: count)
                var places = [CGPoint](repeating: .zero, count: count)
                CTRunGetGlyphs(run, CFRange(), &glyphs)
                CTRunGetPositions(run, CFRange(), &places)
                // A letter that the font lacks comes from another one.
                let attributes = CTRunGetAttributes(run) as NSDictionary
                let used = (attributes[kCTFontAttributeName] as? UIFont) ?? font
                for (glyph, at) in zip(glyphs, places) {
                    // Letters stand on their line, and this canvas counts from the top.
                    var move = CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: at.x, ty: -at.y)
                    if let shape = CTFontCreatePathForGlyph(used, glyph, &move) { path.addPath(shape) }
                }
            }
            let bounds = path.boundingBoxOfPath
            guard !path.isEmpty, bounds.width > 0, bounds.height > 0 else { return }
            let scale = min(place.width / bounds.width, place.height / bounds.height)
            context.saveGState()
            context.translateBy(x: place.midX, y: place.midY)
            context.scaleBy(x: scale, y: scale)
            context.translateBy(x: -bounds.midX, y: -bounds.midY)
            context.setFillColor(UIColor(Color(color)).cgColor)
            context.addPath(path)
            context.fillPath()
            context.restoreGState()
        }
    }
}

extension CGRect {
    fileprivate func middle(_ part: Double) -> CGRect {
        insetBy(dx: width * (1 - part) / 2, dy: height * (1 - part) / 2)
    }
}

extension RGB {
    /// As Qt weighs the three.
    fileprivate var isPale: Bool { (red * 11 + green * 16 + blue * 5) / 32 * 255 > 170 }
}
