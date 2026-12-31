import Meaning
import SwiftUI

/// What a session belongs to, in the desktop's colors (`rowcolors` in src/ui/rows/RowDrawing.h).
extension PillField {
    var color: RGB {
        switch self {
        case .project: RGB(0x3B82F6)
        case .machine: RGB(0x14A092)
        case .account: RGB(0xA855F7)
        case .agent: RGB(0x64748B)
        }
    }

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
        let (ground, ink) = isDark ? (RGB(0), RGB(0xFFFFFF)) : (RGB(0xFFFFFF), RGB(0))
        let share = isPlain ? 0 : isDark ? 0.16 : 0.08
        let tint = field.color.mixed(with: ink, by: isDark ? 0.45 : 0.25)
        let label = isIcon ? "" : look.label(for: field.shortName(of: text))
        let picture = PillIcons.shared.picture(looks.image(of: look.icon))
        // Until the set is read, and for one that is not known here, the field's own.
        let chosen = PillIcons.shared.icon(look.icon)
        let color = chosen?.icon.color(ink: tint, ground: ground.mixed(with: field.color, by: share)) ?? tint
        return HStack(spacing: 4) {
            if let picture {
                ImagePicture(picture, size: 12)
            } else {
                IconPicture(chosen?.drawn ?? field.icon(of: text), Color(color), size: 12)
            }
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
        .task(id: look.icon) { if !look.icon.isEmpty, picture == nil { await PillIcons.shared.read() } }
    }
}
