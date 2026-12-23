import Foundation

// Texts are compared here by the code of each letter, as the desktop and Android do: the same in
// every language of the system. Swift's own `==` and `<` take two ways to write "é" for one.

func isDigit(_ byte: UInt8) -> Bool { byte >= UInt8(ascii: "0") && byte <= UInt8(ascii: "9") }

func isLetter(_ byte: UInt8) -> Bool {
    let small = byte | 0x20
    return small >= UInt8(ascii: "a") && small <= UInt8(ascii: "z")
}

/// Of a hexadecimal digit, in either case.
func hexDigit(_ byte: UInt8) -> UInt8? {
    switch byte {
    case UInt8(ascii: "0")...UInt8(ascii: "9"): byte - UInt8(ascii: "0")
    case UInt8(ascii: "a")...UInt8(ascii: "f"): byte - UInt8(ascii: "a") + 10
    case UInt8(ascii: "A")...UInt8(ascii: "F"): byte - UInt8(ascii: "A") + 10
    default: nil
    }
}

/// In lower case, two digits for each byte.
func hexText(_ bytes: some Sequence<UInt8>) -> String {
    let digits = Array("0123456789abcdef".utf8)
    return String(decoding: bytes.flatMap { [digits[Int($0 >> 4)], digits[Int($0 & 15)]] }, as: UTF8.self)
}

/// A text to compare, in the order of its characters' codes, which that of its UTF-8 is too.
struct Letters: Hashable, Comparable {
    let bytes: [UInt8]

    init(_ text: String) {
        bytes = Array(text.utf8)
    }

    /// The same for all ways to write it in capital and small letters.
    init(ignoringCase text: String) {
        var bytes = Array(text.utf8)
        for index in bytes.indices {
            let byte = bytes[index]
            guard byte < 0x80 else {
                self.bytes = Array(String(String.UnicodeScalarView(text.unicodeScalars.map(Letters.small))).utf8)
                return
            }
            if byte >= UInt8(ascii: "A") && byte <= UInt8(ascii: "Z") { bytes[index] = byte | 0x20 }
        }
        self.bytes = bytes
    }

    static func < (a: Letters, b: Letters) -> Bool { a.bytes.lexicographicallyPrecedes(b.bytes) }

    func contains(_ other: Letters) -> Bool { firstPlace(of: other) != nil }

    /// Where the other one begins, at `start` or after it.
    func firstPlace(of other: Letters, from start: Int = 0) -> Int? {
        let count = other.bytes.count
        guard let first = other.bytes.first else { return start }
        var at = start
        while at + count <= bytes.count {
            if bytes[at] == first && bytes[at..<(at + count)].elementsEqual(other.bytes) { return at }
            at += 1
        }
        return nil
    }

    /// By way of the capital letter, as two small ones can have the same. One that would become
    /// several letters stays.
    private static func small(_ character: Unicode.Scalar) -> Unicode.Scalar {
        func only(_ text: String) -> Unicode.Scalar? {
            text.unicodeScalars.count == 1 ? text.unicodeScalars.first : nil
        }
        let capital = only(character.properties.uppercaseMapping) ?? character
        return only(capital.properties.lowercaseMapping) ?? capital
    }
}

/// "shop" of "github.com/example/shop".
func lastPart(of path: String) -> String {
    path.utf8.lastIndex(of: UInt8(ascii: "/")).map { String(path[path.utf8.index(after: $0)...]) } ?? path
}

func areSame(_ a: String, _ b: String) -> Bool { Letters(ignoringCase: a) == Letters(ignoringCase: b) }

extension Sequence {
    /// Without those whose key an earlier one has.
    func distinct<Key: Hashable>(by key: (Element) -> Key) -> [Element] {
        var known: Set<Key> = []
        return filter { known.insert(key($0)).inserted }
    }
}
