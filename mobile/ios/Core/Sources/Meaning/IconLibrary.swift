import Foundation

/// An icon that a pill can have. Its shapes are SVG path data in a box of 24 by 24.
public struct LibraryIcon: Hashable, Sendable, Identifiable {
    /// "lucide:laptop", "brand:claude"
    public let id: String
    public let title: String
    /// A logo's, as "rrggbb"; empty for a line icon.
    public let colour: String
    public let keywords: String
    /// How `fill` is filled.
    public let isEvenOdd: Bool
    /// Drawn with a round pen 2 wide.
    public let lines: String
    public let fill: String

    fileprivate init?(line: Slice<UnsafeRawBufferPointer>) {
        let fields = line.split(separator: UInt8(ascii: "\t"), omittingEmptySubsequences: false)
            .map { String(decoding: $0, as: UTF8.self) }
        guard fields.count >= 7, !fields[5].isEmpty || !fields[6].isEmpty else { return nil }
        id = fields[0]
        title = fields[1]
        colour = fields[2]
        keywords = fields[3]
        isEvenOdd = fields[4] == "evenodd"
        lines = fields[5]
        fill = fields[6]
    }
}

/// The bundled icons: general line icons and logos (docs/pills.md, "The icon set"). The same as the
/// desktop's `iconlibrary` (src/ui/style/IconLibrary.h), with the same search.
public struct IconLibrary: Sendable {
    /// AI tools first, then the line icons, then the other logos.
    public let all: [LibraryIcon]
    private let places: [String: Int]

    public init(_ icons: [LibraryIcon]) {
        all = icons
        places = Dictionary(icons.enumerated().map { ($1.id, $0) }, uniquingKeysWith: { $1 })
    }

    /// Reads `icons.tsv`: a line for each, with its ID, title, colour, keywords, rule, lines and fill.
    public init(tsv: Data) {
        // Of the memory itself, as the file has megabytes and a `Data` is slow byte by byte.
        let icons = tsv.withUnsafeBytes { bytes in
            bytes.split(separator: UInt8(ascii: "\n")).compactMap(LibraryIcon.init(line:))
        }
        self.init(icons)
    }

    /// Nil for an unknown ID, such as one from a newer version.
    public func icon(_ id: String) -> LibraryIcon? { places[id].map { all[$0] } }

    /// The icons that have, for every word of the text, a word in their title or keywords that starts
    /// with it. The one with the text as its title comes first, then those whose title starts with it,
    /// then those with it elsewhere in the title. All of them for an empty text.
    public func search(_ text: String) -> [LibraryIcon] {
        let words = text.split(whereSeparator: \.isWhitespace).map(String.init)
        guard !words.isEmpty else { return all }
        let phrase = Letters(ignoringCase: words.joined(separator: " "))
        let starts = words.map(Letters.init(ignoringCase:))
        var ranked: [[LibraryIcon]] = [[], [], [], []]
        for icon in all {
            let title = Letters(ignoringCase: icon.title)
            let keywords = Letters(ignoringCase: icon.keywords)
            guard starts.allSatisfy({ hasWord(title, startingWith: $0) || hasWord(keywords, startingWith: $0) }) else {
                continue
            }
            let rank =
                switch title.firstPlace(of: phrase) {
                case nil: 3
                case 0: title.bytes.count > phrase.bytes.count ? 1 : 0
                default: 2
                }
            ranked[rank].append(icon)
        }
        return ranked.flatMap { $0 }
    }
}

/// Whether a word of the text starts with `start`: "git" is in "Git branch", not in "digit".
private func hasWord(_ text: Letters, startingWith start: Letters) -> Bool {
    var at = text.firstPlace(of: start)
    while let place = at, place > 0, endsInWord(text.bytes[..<place]) {
        at = text.firstPlace(of: start, from: place + 1)
    }
    return at != nil
}

private func endsInWord(_ text: ArraySlice<UInt8>) -> Bool {
    guard let last = text.last else { return false }
    if last < 0x80 { return isLetter(last) || isDigit(last) }
    // The last character is one byte that begins it and up to three that go on.
    let character = text.suffix(4).drop { $0 & 0xc0 == 0x80 }
    guard let scalar = String(decoding: character, as: UTF8.self).unicodeScalars.last else { return false }
    return scalar.properties.isAlphabetic || scalar.properties.generalCategory == .decimalNumber
}
