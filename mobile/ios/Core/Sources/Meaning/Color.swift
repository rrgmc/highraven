import Foundation

/// A color of sRGB, with parts from 0 to 1. For what has to be worked out before a screen draws it.
public struct RGB: Hashable, Sendable {
    public var red: Double
    public var green: Double
    public var blue: Double

    public init(red: Double, green: Double, blue: Double) {
        self.red = red
        self.green = green
        self.blue = blue
    }

    /// 0xRRGGBB
    public init(_ number: Int) {
        func part(_ shift: Int) -> Double { Double(number >> shift & 0xff) / 255 }
        self.init(red: part(16), green: part(8), blue: part(0))
    }

    /// "#rrggbb", as a category has it. Nil for anything else.
    public init?(text: String) {
        guard text.utf8.count == 7, text.utf8.first == UInt8(ascii: "#") else { return nil }
        var number = 0
        for byte in text.utf8.dropFirst() {
            guard let digit = hexDigit(byte) else { return nil }
            number = number << 4 | Int(digit)
        }
        self.init(number)
    }

    /// With so much of the other one in it, from 0 to 1.
    public func mixed(with other: RGB, by share: Double) -> RGB {
        func part(_ path: KeyPath<RGB, Double>) -> Double {
            self[keyPath: path] * (1 - share) + other[keyPath: path] * share
        }
        return RGB(red: part(\.red), green: part(\.green), blue: part(\.blue))
    }

    /// From 1, for two that look alike, to 21, for black on white.
    public func contrast(with other: RGB) -> Double {
        let (low, high) = (min(luminance, other.luminance), max(luminance, other.luminance))
        return (high + 0.05) / (low + 0.05)
    }

    private var luminance: Double {
        func linear(_ part: Double) -> Double { part <= 0.04045 ? part / 12.92 : pow((part + 0.055) / 1.055, 2.4) }
        return 0.2126 * linear(red) + 0.7152 * linear(green) + 0.0722 * linear(blue)
    }
}

extension LibraryIcon {
    /// As on the desktop.
    private static let leastContrast = 1.8

    /// A line icon takes the `ink`, and so does a logo that would hardly show on the `ground`.
    public func color(ink: RGB, ground: RGB) -> RGB { ownColor(on: ground) ?? ink }

    /// That of a logo that shows on the `ground`.
    public func ownColor(on ground: RGB) -> RGB? {
        guard let own = RGB(text: "#" + color), own.contrast(with: ground) >= Self.leastContrast else { return nil }
        return own
    }
}
