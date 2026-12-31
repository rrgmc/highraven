import Meaning
import SwiftUI

/// What a session belongs to, in the desktop's colors (`rowcolors` in src/ui/rows/RowDrawing.h).
extension PillField {
    /// Nil for a level that has no pill.
    init?(_ level: GroupLevel) { self.init(rawValue: level.rawValue) }

    var color: RGB {
        switch self {
        case .project: RGB(0x3B82F6)
        case .machine: RGB(0x14A092)
        case .account: RGB(0xA855F7)
        case .agent: RGB(0x64748B)
        }
    }

    /// For what is drawn in its color.
    func tint(isDark: Bool) -> RGB { color.mixed(with: RGB(isDark ? 0xFFFFFF : 0), by: isDark ? 0.45 : 0.25) }

    /// Whether `icon(of:)` is a drawing of that agent's own, and not the one of all others.
    func hasLogo(_ name: String) -> Bool { self == .agent && OwnIcon.of(agent: name) != .agent }

    /// Its own one, for what has no other. Each agent that the desktop has a drawing for has it here too.
    func icon(of name: String) -> DrawnIcon {
        switch self {
        case .project: OwnIcon.project.drawn
        case .machine: OwnIcon.machine.drawn
        case .account: OwnIcon.account.drawn
        case .agent: OwnIcon.of(agent: name).drawn
        }
    }

    /// "Project: example/shop"
    func spoken(_ name: String) -> String {
        "\(rawValue.prefix(1).uppercased() + rawValue.dropFirst()): \(self == .agent ? Texts.agent(name) : name)"
    }
}

extension RGB {
    /// Of the screen behind a list.
    static func screen(isDark: Bool) -> RGB { RGB(isDark ? 0 : 0xFFFFFF) }
}

extension EnvironmentValues {
    /// How the pills look, as the shown collector has it (docs/pills.md).
    @Entry var pillLooks = PillLooks()
}

/// Quieter than a badge: it names something, and says nothing of how it goes. Nothing for an empty text. A project
/// goes by its short name.
/// VoiceOver says the full name, whatever the look shows.
struct FieldPill: View {
    let field: PillField
    let text: String
    /// Without its name, whatever its look shows.
    let isIcon: Bool
    /// Without an outline, as after a title, which so still stands out.
    let isPlain: Bool
    @Environment(\.pillLooks) private var looks
    @Environment(\.colorScheme) private var scheme

    init(_ field: PillField, _ text: String, isIcon: Bool = false, isPlain: Bool = false) {
        self.field = field
        self.text = text
        self.isIcon = isIcon
        self.isPlain = isPlain
    }

    var body: some View {
        if !text.isEmpty { pill(looks.look(of: field.rawValue, text)) }
    }

    private func pill(_ look: PillLook) -> some View {
        let isDark = scheme == .dark
        let share = isPlain ? 0 : isDark ? 0.16 : 0.08
        let label = isIcon ? "" : look.label(for: field.shortName(of: text))
        return HStack(spacing: 4) {
            FieldIcon(field, text, size: 12, ground: RGB.screen(isDark: isDark).mixed(with: field.color, by: share))
            if label.isEmpty {
                // As high as the others.
                Text(verbatim: " ").font(.caption).frame(width: 0)
            } else {
                Text(label)
                    .font(.caption.weight(.medium))
                    .foregroundStyle(isPlain ? .secondary : .primary)
                    .lineLimit(1)
            }
        }
        .padding(.leading, isPlain ? 0 : 8)
        .padding(.trailing, isPlain ? 0 : label.isEmpty ? 4 : 8)
        .padding(.vertical, isPlain ? 0 : 2)
        .background(Color(field.color).opacity(share), in: .capsule)
        .overlay { if !isPlain { Capsule().strokeBorder(Color(field.color).opacity(0.5)) } }
        .accessibilityElement()
        .accessibilityLabel(field.spoken(text))
    }
}

/// The icon of a pill alone, to show on the `ground`. It grows with the text, and says nothing by itself.
struct FieldIcon: View {
    let field: PillField
    let text: String
    let size: Double
    let ground: RGB
    @Environment(\.pillLooks) private var looks
    @Environment(\.colorScheme) private var scheme

    init(_ field: PillField, _ text: String, size: Double, ground: RGB) {
        self.field = field
        self.text = text
        self.size = size
        self.ground = ground
    }

    var body: some View {
        let id = looks.look(of: field.rawValue, text).icon
        let picture = PillIcons.shared.picture(looks.image(of: id))
        // Until the set is read, and for one that is not known here, the field's own.
        let chosen = PillIcons.shared.icon(id)
        let tint = field.tint(isDark: scheme == .dark)
        Group {
            if let picture {
                ImagePicture(picture, size: size)
            } else {
                IconPicture(
                    chosen?.drawn ?? field.icon(of: text), Color(chosen?.icon.color(ink: tint, ground: ground) ?? tint),
                    size: size)
            }
        }
        .task(id: id) { if !id.isEmpty, picture == nil { await PillIcons.shared.read() } }
    }
}
