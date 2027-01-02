import Meaning
import Observation
import SwiftUI

/// The shapes of an icon, ready to be drawn in any size and color.
struct DrawnIcon {
    let fill: Path
    let isEvenOdd: Bool
    /// Drawn with a round pen.
    let lines: Path
    /// The side of the box that the shapes are in, and how wide the pen is there.
    let box: Double
    let pen: Double

    /// Nil when its shapes cannot be read.
    init?(_ icon: LibraryIcon) {
        guard let fill = pathSteps(of: icon.fill), let lines = pathSteps(of: icon.lines) else { return nil }
        self.init(fill: Path(fill), isEvenOdd: icon.isEvenOdd, lines: Path(lines), box: 24, pen: 2)
    }

    fileprivate init(fill: Path = Path(), isEvenOdd: Bool = false, lines: Path, box: Double, pen: Double) {
        self.fill = fill
        self.isEvenOdd = isEvenOdd
        self.lines = lines
        self.box = box
        self.pen = pen
    }
}

extension Path {
    fileprivate init(_ steps: [PathStep]) {
        self.init()
        func at(_ point: PathPoint) -> CGPoint { CGPoint(x: point.x, y: point.y) }
        for step in steps {
            switch step {
            case .move(let to): move(to: at(to))
            case .line(let to): addLine(to: at(to))
            case .curve(let first, let second, let to): addCurve(to: at(to), control1: at(first), control2: at(second))
            case .close: closeSubpath()
            }
        }
    }
}

/// The icons of the desktop itself (src/ui/style/Icons.cpp), and the rings of a question and of a failure,
/// which it fills.
enum OwnIcon: String, CaseIterable {
    case project = "M2.2,13V3.4H6.4L8,5.4H13.8V13Z"
    case machine =
        "M3,2.8H13A1,1 0 0 1 14,3.8V9.8A1,1 0 0 1 13,10.8H3A1,1 0 0 1 2,9.8V3.8A1,1 0 0 1 3,2.8ZM5.4,13.6H10.6"
    case account = "M5.2,5.2A2.8,2.8 0 1 1 10.8,5.2A2.8,2.8 0 1 1 5.2,5.2ZM2.8,13.8C3.2,8.8 12.8,8.8 13.2,13.8"
    case agent =
        "M4.4,5.4H11.6A1.6,1.6 0 0 1 13.2,7V11.6A1.6,1.6 0 0 1 11.6,13.2H4.4A1.6,1.6 0 0 1 2.8,11.6V7A1.6,1.6 0 0 1 4.4,5.4ZM8,5.4V2.6M5.6,9.2a0.3,0.3 0,1 0,0.6 0a0.3,0.3 0,1 0,-0.6 0M9.8,9.2a0.3,0.3 0,1 0,0.6 0a0.3,0.3 0,1 0,-0.6 0"
    case claude =
        "M4.2,2.8H11.8A2,2 0 0 1 13.8,4.8V8.8A2,2 0 0 1 11.8,10.8H4.2A2,2 0 0 1 2.2,8.8V4.8A2,2 0 0 1 4.2,2.8ZM5,10.8V13.6L8,10.8"
    case codex = "M5,4.4L1.8,8L5,11.6M11,4.4L14.2,8L11,11.6M9.2,3.4L6.8,12.6"
    case gemini = "M3,2.8C6.3,4.4 9.7,4.4 13,2.8M3,13.2C6.3,11.6 9.7,11.6 13,13.2M6.2,4V12M9.8,4V12"
    case antigravity = "M3,13.4H13M8,10.6V2.8M4.6,6.2L8,2.8L11.4,6.2"
    case cursor = "M8,3.8V12.2M5.4,2.6L8,3.8L10.6,2.6M5.4,13.4L8,12.2L10.6,13.4"
    case grok = "M2.8,7a4.2,4.2 0,1 0,8.4 0a4.2,4.2 0,1 0,-8.4 0M10.1,10.1L13.4,13.4"
    case question =
        "M1.8,8a6.2,6.2 0,1 0,12.4 0a6.2,6.2 0,1 0,-12.4 0M6.1,6.4C6.1,4.1 9.9,4.1 9.9,6.4C9.9,7.7 8,7.7 8,9.2M8,11.4V11.5"
    case failure = "M1.8,8a6.2,6.2 0,1 0,12.4 0a6.2,6.2 0,1 0,-12.4 0M8,4.5V9M8,11.4V11.5"
    case tasks = "M2,4.6L3.6,6.2L6.4,2.8M9,4.6H14M9,11.6H14M2.5,11.6a1.7,1.7 0,1 0,3.4 0a1.7,1.7 0,1 0,-3.4 0"
    case summary = "M2.4,3.8H13.6M2.4,8H13.6M2.4,12.2H8.6"
    case branch =
        "M2.9,3.6a1.7,1.7 0,1 0,3.4 0a1.7,1.7 0,1 0,-3.4 0M2.9,12.4a1.7,1.7 0,1 0,3.4 0a1.7,1.7 0,1 0,-3.4 0M9.9,5.2a1.7,1.7 0,1 0,3.4 0a1.7,1.7 0,1 0,-3.4 0M4.6,5.3V10.7M11.6,6.9C11.6,9.6 4.6,7.8 4.6,10.7"
    /// All pull requests of a session.
    case pulls = "M2.4,3.4H4.6L9,8H13.6M2.4,12.6H4.6L9,8M10.8,5.2L13.6,8L10.8,10.8"

    case bell =
        "M2.8,11.6C4.6,10.2 4.2,8.4 4.4,6.6C4.7,1.4 11.3,1.4 11.6,6.6C11.8,8.4 11.4,10.2 13.2,11.6ZM7.7,13.8a0.3,0.3 0,1 0,0.6 0a0.3,0.3 0,1 0,-0.6 0"

    /// A sheet with a folded corner.
    case note = "M2.6,2.6H13.4V9.2L9.2,13.4H2.6ZM13.4,9.2H9.2V13.4"
    /// A pencil: the title is mine.
    case edit = "M2.6,13.4L3.4,10L10.8,2.6L13.4,5.2L6,12.6ZM9,4.4L11.6,7"
    /// A flag: a level or a switch whose own icon is not known here.
    case level = "M4,2.2V14M4,3H12.8L10.6,5.9L12.8,8.8H4"

    var drawn: DrawnIcon { Self.all[self] ?? DrawnIcon(lines: Path(), box: 16, pen: 1.4) }

    /// A robot for one that has no drawing, as on the desktop.
    static func of(agent: String) -> OwnIcon {
        switch agent {
        case "claude": .claude
        case "codex": .codex
        case "gemini": .gemini
        case "antigravity": .antigravity
        case "cursor": .cursor
        case "grok": .grok
        default: .agent
        }
    }

    private static let all = Dictionary(
        uniqueKeysWithValues: allCases.map {
            ($0, DrawnIcon(lines: Path(pathSteps(of: $0.rawValue) ?? []), box: 16, pen: 1.4))
        })
}

extension DrawnIcon {
    /// For a menu, which takes no view. In the color of its line.
    @MainActor
    var menuImage: Image {
        let side = 20.0
        let place = CGRect(x: 0, y: 0, width: side, height: side)
        let picture = UIGraphicsImageRenderer(size: place.size).image { context in
            draw(in: context.cgContext, place, UIColor.black.cgColor)
        }
        return Image(uiImage: picture).renderingMode(.template)
    }

    /// In a square place of a canvas that counts from the top.
    func draw(in canvas: CGContext, _ place: CGRect, _ color: CGColor) {
        let scale = place.width / box
        let shape = CGAffineTransform(translationX: place.minX, y: place.minY).scaledBy(x: scale, y: scale)
        canvas.setFillColor(color)
        canvas.setStrokeColor(color)
        canvas.setLineWidth(pen * scale)
        canvas.setLineCap(.round)
        canvas.setLineJoin(.round)
        canvas.addPath(fill.applying(shape).cgPath)
        canvas.fillPath(using: isEvenOdd ? .evenOdd : .winding)
        canvas.addPath(lines.applying(shape).cgPath)
        canvas.strokePath()
    }
}

/// Says nothing by itself: what it stands for is always beside it, or said by what holds it.
struct IconPicture: View {
    let icon: DrawnIcon
    let color: Color
    /// It grows with the text.
    @ScaledMetric(relativeTo: .caption) private var side = 12.0

    init(_ icon: DrawnIcon, _ color: Color, size: Double) {
        self.icon = icon
        self.color = color
        _side = ScaledMetric(wrappedValue: size, relativeTo: .caption)
    }

    var body: some View { FixedIcon(icon: icon, color: color, side: side) }
}

/// The same with a side that does not grow by itself.
struct FixedIcon: View {
    let icon: DrawnIcon
    let color: Color
    let side: Double

    var body: some View {
        let scale = side / icon.box
        let pen = StrokeStyle(lineWidth: icon.pen * scale, lineCap: .round, lineJoin: .round)
        ZStack {
            Scaled(path: icon.fill, scale: scale).fill(color, style: FillStyle(eoFill: icon.isEvenOdd))
            Scaled(path: icon.lines, scale: scale).stroke(color, style: pen)
        }
        .frame(width: side, height: side)
        .accessibilityHidden(true)
    }

    private struct Scaled: Shape {
        let path: Path
        let scale: Double

        func path(in rect: CGRect) -> Path { path.applying(CGAffineTransform(scaleX: scale, y: scale)) }
    }
}

/// An image in its own colors. It says nothing by itself, as an `IconPicture`.
struct ImagePicture: View {
    let image: UIImage
    /// It grows with the text.
    @ScaledMetric(relativeTo: .caption) private var side = 12.0

    init(_ image: UIImage, size: Double) {
        self.image = image
        _side = ScaledMetric(wrappedValue: size, relativeTo: .caption)
    }

    var body: some View {
        Image(uiImage: image)
            .resizable()
            .interpolation(.high)
            .frame(width: side, height: side)
            .clipShape(.rect(cornerRadius: side * 0.2))
            .accessibilityHidden(true)
    }
}

/// The icon set of the app, read once, and only when the first pill needs an icon of it.
@MainActor
@Observable
final class PillIcons {
    static let shared = PillIcons()

    struct Chosen {
        let icon: LibraryIcon
        let drawn: DrawnIcon
    }

    /// Nil until it is read, which takes a moment.
    private(set) var library: IconLibrary?
    @ObservationIgnored private var reading: Task<IconLibrary?, Never>?
    @ObservationIgnored private var drawn: [String: Chosen] = [:]
    // An ID is always of the same image.
    @ObservationIgnored private let pictures = NSCache<NSString, UIImage>()

    /// Nil until the set is read, for one that only a newer version has, and for none.
    func icon(_ id: String) -> Chosen? {
        if id.isEmpty { return nil }
        guard let library else { return nil }
        if let known = drawn[id] { return known }
        guard let icon = library.icon(id), let shapes = DrawnIcon(icon) else { return nil }
        let chosen = Chosen(icon: icon, drawn: shapes)
        drawn[id] = chosen
        return chosen
    }

    /// Nil for none, and for one that cannot be read.
    func picture(_ image: PillImage?) -> UIImage? {
        guard let image else { return nil }
        if let known = pictures.object(forKey: image.id as NSString) { return known }
        guard let read = UIImage(data: image.png) else { return nil }
        pictures.setObject(read, forKey: image.id as NSString)
        return read
    }

    /// The set is there after it, unless it cannot be read.
    func read() async {
        if library != nil { return }
        let reading = self.reading ?? Task { await Self.readFile() }
        self.reading = reading
        let read = await reading.value
        if library == nil { library = read }
        self.reading = nil
    }

    @concurrent
    private nonisolated static func readFile() async -> IconLibrary? {
        guard let file = Bundle.main.url(forResource: "icons", withExtension: "tsv") else { return nil }
        return (try? Data(contentsOf: file, options: .mappedIfSafe)).map(IconLibrary.init(tsv:))
    }
}
