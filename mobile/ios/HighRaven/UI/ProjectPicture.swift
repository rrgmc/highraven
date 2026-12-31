import Meaning
import SwiftUI

/// The picture of a project as its notifications have it (`NoticePicture`), without their badge: the icon that was
/// chosen for its pill, or its initials on a color. An empty project leaves the place empty. VoiceOver says the
/// project where it `isSpoken`, as nothing else in the row does then.
struct ProjectPicture: View {
    let project: String
    let side: Double
    let isSpoken: Bool
    @Environment(\.pillLooks) private var looks

    var body: some View {
        let chosen = looks.look(of: PillField.project.rawValue, project).icon
        let image = PillIcons.shared.picture(looks.image(of: chosen))
        Group {
            if project.isEmpty {
                Color.clear
            } else if let image {
                Image(uiImage: image).resizable().interpolation(.high).clipShape(.rect(cornerRadius: side * 0.22))
            } else {
                tile(PillIcons.shared.icon(chosen))
            }
        }
        .frame(width: side, height: side)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(PillField.project.spoken(project))
        .accessibilityHidden(!isSpoken || project.isEmpty)
        .task(id: chosen) { if !chosen.isEmpty, image == nil { await PillIcons.shared.read() } }
    }

    private func tile(_ icon: PillIcons.Chosen?) -> some View {
        // A logo has its own color for the tile, as its app's icon mostly has.
        let own = icon.flatMap { RGB(text: "#" + $0.icon.color) }
        let color = own ?? RGB(text: ProjectSign.color(of: project)) ?? RGB(0)
        let ink = Color(color.isPale ? RGB(0) : RGB(0xFFFFFF))
        return RoundedRectangle(cornerRadius: side * 0.22).fill(Color(color)).overlay {
            if let icon {
                FixedIcon(icon: icon.drawn, color: ink, side: side * 0.7)
            } else {
                // By the tile, and not by the size of the texts again.
                Text(ProjectSign.initials(of: project))
                    .font(.system(size: side * 0.42, weight: .bold))
                    .foregroundStyle(ink)
                    .lineLimit(1)
                    .fixedSize()
            }
        }
    }
}
