import CryptoKit
import Foundation

/// An icon that somebody took from a file: a PNG of 128 by 128 pixels (docs/pills.md, "An icon from a file").
public struct PillImage: Hashable, Sendable {
    private static let prefix = "image:"
    private static let side: UInt8 = 128
    private static let mostBytes = 80 * 1024
    // The signature, and the head of the first block up to the width and the height.
    private static let start =
        [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52]
        + [0, 0, 0, side, 0, 0, 0, side]

    /// What a look calls it: "image:" and the start of its hash.
    public let id: String
    public let png: Data

    /// Nil for what is no such image, or not the one of this ID.
    public init?(id: String, base64: String) {
        guard Self.isID(id), !base64.isEmpty, base64.utf8.count <= Self.mostBytes / 3 * 4 + 4,
            let png = Data(base64Encoded: base64), png.count <= Self.mostBytes, png.starts(with: Self.start),
            id == Self.prefix + SHA256.hash(data: png).prefix(16).map({ hexadecimal($0) }).joined()
        else { return nil }
        self.id = id
        self.png = png
    }

    /// Whether a look with this icon means an image, also one that is not known here.
    public static func isID(_ icon: String) -> Bool { icon.hasPrefix(prefix) }

    // The ID is that of its bytes.
    public static func == (one: PillImage, other: PillImage) -> Bool { one.id == other.id }

    public func hash(into hasher: inout Hasher) { hasher.combine(id) }
}

private func hexadecimal(_ byte: UInt8) -> String {
    let digits = String(byte, radix: 16)
    return byte < 16 ? "0" + digits : digits
}
