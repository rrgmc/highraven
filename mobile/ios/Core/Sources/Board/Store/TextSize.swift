/// A text size of the app's own, for one who wants more on the screen than the system's leaves (docs/mobile.md,
/// "Text size"). In percent, as the system names its sizes in the Control Center.
public enum TextSize: Int, CaseIterable, Sendable {
    case percent80 = 80
    case percent85 = 85
    case percent90 = 90
    case percent100 = 100
    case percent110 = 110
    case percent120 = 120
    case percent135 = 135
    case percent160 = 160
}
