import Meaning
import SwiftUI
import UIKit

/// What a color says. The same kinds and colors as on the desktop and on Android, and always beside a
/// word: no state is told by its color alone.
enum Tone: Hashable {
    /// Waits for me.
    case attention
    case bad
    case good
    case busy
    /// Goes on after the turn, in the background.
    case elsewhere
    case merged
    /// Waits for CI, and then goes on by itself.
    case waiting
    /// A time left that is over. Not amber or red, as it neither waits for me nor failed.
    case late
    case neutral

    /// Of a dot, a bar, an outline or an icon on the screen's own color.
    var mark: Color { shades.mark }
    /// Behind a word in `ink`.
    var fill: Color { shades.fill }
    var ink: Color { shades.ink }

    private struct Shades {
        let mark: Color
        let fill: Color
        let ink: Color

        /// In light, then in dark.
        init(_ mark: (Int, Int), _ fill: (Int, Int), _ ink: (Int, Int)) {
            self.mark = Color(light: mark.0, dark: mark.1)
            self.fill = Color(light: fill.0, dark: fill.1)
            self.ink = Color(light: ink.0, dark: ink.1)
        }
    }

    // Made once, as every badge asks for them.
    private static let attentionShades = Shades((0xD97706, 0xFBBF24), (0xFEF3C7, 0x78350F), (0x78350F, 0xFDE68A))
    private static let badShades = Shades((0xDC2626, 0xF87171), (0xFEE2E2, 0x7F1D1D), (0x991B1B, 0xFECACA))
    private static let goodShades = Shades((0x15803D, 0x4ADE80), (0xDCFCE7, 0x14532D), (0x166534, 0xBBF7D0))
    private static let busyShades = Shades((0x2563EB, 0x60A5FA), (0xDBEAFE, 0x1E3A8A), (0x1E40AF, 0xBFDBFE))
    private static let elsewhereShades = Shades((0x0F766E, 0x2DD4BF), (0xCCFBF1, 0x134E4A), (0x115E59, 0x99F6E4))
    private static let mergedShades = Shades((0x9333EA, 0xC084FC), (0xF3E8FF, 0x581C87), (0x6B21A8, 0xE9D5FF))
    private static let lateShades = Shades((0xDB2777, 0xF472B6), (0xFCE7F3, 0x831843), (0x9D174D, 0xFBCFE8))
    private static let neutralShades = Shades((0x71717A, 0xA1A1AA), (0xE4E4E7, 0x3F3F46), (0x3F3F46, 0xE4E4E7))

    private var shades: Shades {
        switch self {
        case .attention: Self.attentionShades
        case .bad: Self.badShades
        case .good: Self.goodShades
        case .busy: Self.busyShades
        case .elsewhere: Self.elsewhereShades
        case .merged, .waiting: Self.mergedShades
        case .late: Self.lateShades
        case .neutral: Self.neutralShades
        }
    }
}

extension Color {
    /// Of the bell of a session that sent a notification: yellow, not the amber of `Tone.attention`, and dark
    /// enough on white.
    static let notified = Color(light: 0xB88700, dark: 0xFACC15)
    /// Of a solid badge, under white text: `Tone.attention`, but dark enough for it.
    static let urgent = Color(light: 0xB45309, dark: 0xB45309)
    /// Of the badge "New", under white text.
    static let news = Color(light: 0x2563EB, dark: 0x2563EB)
}

extension Tone {
    init(_ state: SessionState) {
        self =
            switch state {
            case .needsInput: .attention
            case .working: .busy
            case .background: .elsewhere
            case .error: .bad
            case .finished: .good
            case .idle, .ended, .unknown: .neutral
            }
    }

    init(_ kind: StatusKind) {
        self =
            switch kind {
            case .needsYou: .attention
            case .failed: .bad
            case .working: .busy
            case .background: .elsewhere
            case .waiting: .waiting
            case .finished: .good
            // One that is set aside is not to stand out.
            case .setAside, .idle, .ended, .unknown: .neutral
            }
    }

    init(_ session: Session) {
        switch session.status.kind {
        // What does not count is not to stand out.
        case .needsYou where session.isLeftOut, .failed where session.isLeftOut: self = .neutral
        default: self.init(session.status.kind)
        }
    }

    init(_ problem: PullStatus.Problem) { self = problem == .changesRequested ? .attention : .bad }

    init(_ wait: PullWait.Kind) {
        self =
            switch wait {
            case .conflict, .checksFailed: .bad
            case .changesRequested: .attention
            case .approved: .good
            case .queue: .busy
            }
    }

    init(_ pull: PullStatus) {
        if pull.isOpen {
            self = pull.isDraft ? .neutral : .good
        } else {
            self =
                switch pull.state {
                case "merged": .merged
                case "closed": .bad
                default: .neutral
                }
        }
    }

    init(_ tag: TagStatus) {
        guard let checks = tag.checks, tag.status.isEmpty else {
            self = .neutral
            return
        }
        self = checks.failed > 0 ? .bad : checks.isRunning ? .busy : .good
    }

    /// Of the checks that passed: green only once none runs or waits, so that green says that CI is done.
    init(passedIn checks: Checks) {
        self = checks.isRunning ? .busy : .good
    }

    init(_ entry: Activity) {
        switch entry.kind {
        case .stuck: self = .attention
        case .need: self = entry.failure == nil ? .attention : .bad
        // Green is for a session that is done, not for a step.
        case .summary, .notice, .end, .steps, .pull, .tag, .compact: self = .neutral
        case .start, .state: self.init(entry.state)
        }
    }

    /// How full the context is.
    init(_ tokens: Tokens) {
        let share = tokens.window > 0 ? Double(tokens.context) / Double(tokens.window) : 0
        self = share >= 0.9 ? .bad : share >= 0.8 ? .attention : .neutral
    }
}

extension RowGround {
    /// Faint enough for the text and the badges on it, and see-through. The last active one has the
    /// desktop's cyan (`kLatest` in src/ui/rows/SessionDelegate.cpp), as much of it as `strength` says.
    func fill(_ strength: Double = 1) -> some View {
        let share = isLatest ? strength : 0
        return ZStack {
            if isStriped { Self.stripeColor.opacity(1 - share) }
            if isLatest { Self.latestColor.opacity(share) }
            if needsMe { Self.needsMeColor }
        }
    }

    private static let stripeColor = Color(light: 0x000000, 0.04, dark: 0xFFFFFF, 0.05)
    /// The desktop's `attention`, and as much of it (src/ui/rows/RowDrawing.h).
    private static let needsMeColor = Color(light: 0xD97706, 0.14, dark: 0xD97706, 0.2)
    private static let latestColor = Color(light: 0x06B6D4, 0.06, dark: 0x06B6D4, 0.09)
}

extension Color {
    /// Behind the heading of a group, clearly stronger than the shade of every other session.
    static let headingBand = Color(light: 0x000000, 0.1, dark: 0xFFFFFF, 0.13)

    init(_ rgb: RGB) {
        self.init(.sRGB, red: rgb.red, green: rgb.green, blue: rgb.blue)
    }

    /// 0xRRGGBB, for each look of the system.
    init(light: Int, dark: Int) { self.init(light: light, 1, dark: dark, 1) }

    init(light: Color, dark: Color) {
        let (light, dark) = (UIColor(light), UIColor(dark))
        self.init(uiColor: UIColor { $0.userInterfaceStyle == .dark ? dark : light })
    }

    /// Each with how much of it covers what is behind.
    init(light: Int, _ lightShare: Double, dark: Int, _ darkShare: Double) {
        let light = UIColor(Color(RGB(light)).opacity(lightShare))
        let dark = UIColor(Color(RGB(dark)).opacity(darkShare))
        self.init(uiColor: UIColor { $0.userInterfaceStyle == .dark ? dark : light })
    }
}
