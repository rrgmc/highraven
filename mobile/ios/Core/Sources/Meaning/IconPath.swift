import Foundation

/// A place in the box of an icon, from its top left corner.
public struct PathPoint: Hashable, Sendable {
    public var x: Double
    public var y: Double

    public init(_ x: Double, _ y: Double) {
        self.x = x
        self.y = y
    }

    static func + (a: PathPoint, b: PathPoint) -> PathPoint { PathPoint(a.x + b.x, a.y + b.y) }
    static func - (a: PathPoint, b: PathPoint) -> PathPoint { PathPoint(a.x - b.x, a.y - b.y) }
    static func * (a: PathPoint, by: Double) -> PathPoint { PathPoint(a.x * by, a.y * by) }
}

/// What a pen does next. Every curve is a cubic one, and every place counts from the corner of the box.
public enum PathStep: Hashable, Sendable {
    case move(PathPoint)
    case line(PathPoint)
    case curve(PathPoint, PathPoint, to: PathPoint)
    case close
}

/// Reads the path data of SVG, of which SwiftUI draws nothing by itself. Nil for what is none. It is all or
/// nothing, as half an icon would look like another one.
public func pathSteps(of data: String) -> [PathStep]? {
    var reader = PathReader(bytes: Array(data.utf8))
    return reader.read()
}

private struct PathReader {
    let bytes: [UInt8]
    var at = 0
    var steps: [PathStep] = []
    /// Where the pen is.
    var pen = PathPoint(0, 0)
    /// Where the part began, and where it ends when it is closed.
    var start = PathPoint(0, 0)
    /// The last control point, which a smooth curve of the same kind mirrors.
    var control: (point: PathPoint, isCubic: Bool)?

    init(bytes: [UInt8]) {
        self.bytes = bytes
    }

    mutating func read() -> [PathStep]? {
        skipSpace()
        while at < bytes.count {
            let command = bytes[at]
            guard isLetter(command), !steps.isEmpty || command | 0x20 == UInt8(ascii: "m") else { return nil }
            at += 1
            guard run(command) else { return nil }
        }
        return steps
    }

    /// A command, and again for as long as numbers follow.
    private mutating func run(_ command: UInt8) -> Bool {
        let isRelative = command & 0x20 != 0
        let kind = Character(Unicode.Scalar(command | 0x20))
        if kind == "z" {
            steps.append(.close)
            pen = start
            control = nil
            skipSpace()
            return true
        }
        var isFirst = true
        repeat {
            let origin = isRelative ? pen : PathPoint(0, 0)
            guard step(kind, from: origin, isFirst: isFirst) else { return false }
            isFirst = false
            skipSpace(andComma: true)
        } while at < bytes.count && !isLetter(bytes[at])
        return true
    }

    private mutating func step(_ kind: Character, from origin: PathPoint, isFirst: Bool) -> Bool {
        var next: (point: PathPoint, isCubic: Bool)?
        defer { control = next }
        switch kind {
        case "m":
            guard let to = point(origin) else { return false }
            // Further places after the first one are lines.
            if isFirst { begin(at: to) } else { line(to: to) }
        case "l":
            guard let to = point(origin) else { return false }
            line(to: to)
        case "h":
            guard let x = number() else { return false }
            line(to: PathPoint(origin.x + x, pen.y))
        case "v":
            guard let y = number() else { return false }
            line(to: PathPoint(pen.x, origin.y + y))
        case "c":
            guard let first = point(origin), let second = point(origin), let to = point(origin) else { return false }
            curve(first, second, to: to)
            next = (second, true)
        case "s":
            let first = mirrored(isCubic: true)
            guard let second = point(origin), let to = point(origin) else { return false }
            curve(first, second, to: to)
            next = (second, true)
        case "q":
            guard let middle = point(origin), let to = point(origin) else { return false }
            quadratic(middle, to: to)
            next = (middle, false)
        case "t":
            let middle = mirrored(isCubic: false)
            guard let to = point(origin) else { return false }
            quadratic(middle, to: to)
            next = (middle, false)
        case "a":
            guard let radii = point(PathPoint(0, 0)), let turn = number(), let isLarge = flag(),
                let isClockwise = flag(), let to = point(origin)
            else { return false }
            arc(radii, turnedBy: turn, isLarge: isLarge, isClockwise: isClockwise, to: to)
        default: return false
        }
        return true
    }

    private func mirrored(isCubic: Bool) -> PathPoint {
        guard let control, control.isCubic == isCubic else { return pen }
        return pen * 2 - control.point
    }

    private mutating func begin(at point: PathPoint) {
        steps.append(.move(point))
        pen = point
        start = point
    }

    private mutating func line(to point: PathPoint) {
        beginAgain()
        steps.append(.line(point))
        pen = point
    }

    private mutating func curve(_ first: PathPoint, _ second: PathPoint, to point: PathPoint) {
        beginAgain()
        steps.append(.curve(first, second, to: point))
        pen = point
    }

    /// After a closed part, one without a move of its own begins where that began.
    private mutating func beginAgain() {
        if steps.last == .close { steps.append(.move(pen)) }
    }

    private mutating func quadratic(_ middle: PathPoint, to point: PathPoint) {
        curve(pen + (middle - pen) * (2 / 3), point + (middle - point) * (2 / 3), to: point)
    }

    /// Part of an ellipse, as the specification of SVG works it out (its appendix on arcs), in curves of a
    /// quarter at most.
    private mutating func arc(
        _ radii: PathPoint, turnedBy degrees: Double, isLarge: Bool, isClockwise: Bool, to end: PathPoint
    ) {
        if end == pen { return }
        var (rx, ry) = (abs(radii.x), abs(radii.y))
        if rx == 0 || ry == 0 { return line(to: end) }
        let turn = degrees * .pi / 180
        let (sine, cosine) = (sin(turn), cos(turn))
        // The start as seen from the middle between both ends, with the ellipse not turned.
        let half = (pen - end) * 0.5
        let x = cosine * half.x + sine * half.y
        let y = cosine * half.y - sine * half.x
        // One that is too small to reach grows until it does.
        let reach = (x * x) / (rx * rx) + (y * y) / (ry * ry)
        if reach > 1 {
            rx *= reach.squareRoot()
            ry *= reach.squareRoot()
        }
        let below = rx * rx * y * y + ry * ry * x * x
        let away = max(0, (rx * rx * ry * ry - below) / below).squareRoot() * (isLarge == isClockwise ? -1 : 1)
        let (centreX, centreY) = (away * rx * y / ry, -away * ry * x / rx)
        let middle = (pen + end) * 0.5
        func place(_ x: Double, _ y: Double) -> PathPoint {
            PathPoint(middle.x + cosine * x - sine * y, middle.y + sine * x + cosine * y)
        }
        let from = atan2((y - centreY) / ry, (x - centreX) / rx)
        var sweep = atan2((-y - centreY) / ry, (-x - centreX) / rx) - from
        if isClockwise && sweep < 0 { sweep += 2 * .pi }
        if !isClockwise && sweep > 0 { sweep -= 2 * .pi }

        let count = max(1, Int((abs(sweep) / (.pi / 2) - 1e-9).rounded(.up)))
        let part = sweep / Double(count)
        let pull = 4 / 3 * tan(part / 4)
        for number in 0..<count {
            let (a, b) = (from + part * Double(number), from + part * Double(number + 1))
            let first = place(centreX + rx * (cos(a) - pull * sin(a)), centreY + ry * (sin(a) + pull * cos(a)))
            let second = place(centreX + rx * (cos(b) + pull * sin(b)), centreY + ry * (sin(b) - pull * cos(b)))
            // The last one ends exactly where it was said.
            let to = number == count - 1 ? end : place(centreX + rx * cos(b), centreY + ry * sin(b))
            curve(first, second, to: to)
        }
    }

    // The numbers.

    private mutating func point(_ origin: PathPoint) -> PathPoint? {
        guard let x = number(), let y = number() else { return nil }
        return PathPoint(origin.x + x, origin.y + y)
    }

    /// "-1.5e-3". The next one can begin right after it, with its sign or its point: "1-2", ".5.5".
    private mutating func number() -> Double? {
        skipSpace(andComma: true)
        let begin = at
        if at < bytes.count, "+-".utf8.contains(bytes[at]) { at += 1 }
        var digits = skipDigits()
        if at < bytes.count, bytes[at] == UInt8(ascii: ".") {
            at += 1
            digits += skipDigits()
        }
        guard digits > 0 else { return nil }
        let end = at
        if at < bytes.count, bytes[at] | 0x20 == UInt8(ascii: "e") {
            at += 1
            if at < bytes.count, "+-".utf8.contains(bytes[at]) { at += 1 }
            if skipDigits() == 0 { at = end }
        }
        guard let number = Double(String(decoding: bytes[begin..<at], as: UTF8.self)), number.isFinite else {
            return nil
        }
        return number
    }

    /// One digit, 0 or 1, which nothing has to part from what follows: "0 01.5.5".
    private mutating func flag() -> Bool? {
        skipSpace(andComma: true)
        guard at < bytes.count, "01".utf8.contains(bytes[at]) else { return nil }
        at += 1
        return bytes[at - 1] == UInt8(ascii: "1")
    }

    private mutating func skipDigits() -> Int {
        let begin = at
        while at < bytes.count, isDigit(bytes[at]) { at += 1 }
        return at - begin
    }

    private mutating func skipSpace(andComma takesComma: Bool = false) {
        var mayTakeComma = takesComma
        while at < bytes.count {
            if mayTakeComma && bytes[at] == UInt8(ascii: ",") {
                mayTakeComma = false
            } else if !" \t\n\r".utf8.contains(bytes[at]) {
                return
            }
            at += 1
        }
    }
}
