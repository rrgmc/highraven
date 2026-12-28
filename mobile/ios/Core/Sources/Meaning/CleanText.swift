import Foundation

/// The longest question, in characters.
let maxLine = 300

private let maxShownName = 64

/// What Qt calls white space.
func isSpace(_ character: Unicode.Scalar) -> Bool {
    switch character.value {
    case 0x09...0x0d, 0x20, 0x85, 0xa0: return true
    case ..<0x80: return false
    default:
        switch character.properties.generalCategory {
        case .spaceSeparator, .lineSeparator, .paragraphSeparator: return true
        default: return false
        }
    }
}

func trimmed(_ text: String) -> String {
    guard let first = text.unicodeScalars.first, let last = text.unicodeScalars.last, isSpace(first) || isSpace(last)
    else { return text }
    let start = text.unicodeScalars.drop(while: isSpace)
    let end = start.lastIndex { !isSpace($0) }
    return end.map { String(start[...$0]) } ?? ""
}

func withoutControls(_ text: String) -> String {
    String(String.UnicodeScalarView(text.unicodeScalars.filter { !isControl($0) || isSpace($0) }))
}

func isControl(_ character: Unicode.Scalar) -> Bool {
    character.value < 0x20 || (0x7f...0x9f).contains(character.value)
}

/// Runs of white space as one space, and none at the ends. The bullets of a summary keep its lines apart.
public func oneLine(_ text: String) -> String {
    var line = String.UnicodeScalarView()
    for character in text.unicodeScalars {
        if !isSpace(character) {
            line.append(character)
        } else if let last = line.last, last != " " {
            line.append(" ")
        }
    }
    if line.last == " " { line.removeLast() }
    return String(line)
}

/// A character is one of Unicode here, as on the desktop: an emoji can be several.
private func firstCharacters(_ text: String, _ count: Int) -> String {
    let characters = text.unicodeScalars
    guard let end = characters.index(characters.startIndex, offsetBy: count, limitedBy: characters.endIndex) else {
        return text
    }
    return String(characters[..<end])
}

/// Most texts are clean, which this sees at once: ASCII, with single spaces and only within it.
private func isClean(_ text: String, _ maxLength: Int) -> Bool {
    var before = UInt8(ascii: " ")
    for byte in text.utf8 {
        guard (0x20..<0x7f).contains(byte), byte != UInt8(ascii: " ") || before != UInt8(ascii: " ") else {
            return false
        }
        before = byte
    }
    return text.isEmpty || (before != UInt8(ascii: " ") && text.utf8.count <= maxLength)
}

/// The text as one line of at most so many characters: control characters are dropped, and a longer
/// line is cut, ending in "…". Doing it again changes nothing.
func cleanLine(_ text: String, maxLength: Int = maxLine) -> String {
    if isClean(text, maxLength) { return text }
    let line = oneLine(withoutControls(text))
    if line.unicodeScalars.count <= maxLength { return line }
    return trimmed(firstCharacters(line, maxLength - 1)) + "…"
}

/// For names, IDs and folders: without control characters and white space around it, and cut.
func cleanName(_ text: String, maxLength: Int) -> String {
    if isClean(text, maxLength) { return text }
    return trimmed(firstCharacters(trimmed(withoutControls(text)), maxLength))
}

/// Whether the name of a machine or a collector may be shown as it is. One from another program that
/// may not is refused, not repaired: it stands beside a number that a person compares.
public func isShownName(_ name: String) -> Bool { !name.isEmpty && Letters(name) == Letters(shownName(name)) }

/// Makes one's own name fit: no control or formatting characters, and at most 64 places, of which an
/// emoji takes two or more.
public func shownName(_ text: String) -> String {
    var name = String.UnicodeScalarView()
    var places = 0
    for character in oneLine(text).unicodeScalars where isShown(character) {
        places += UTF16.width(character)
        if places > maxShownName { break }
        name.append(character)
    }
    // What was left out may have stood between two spaces.
    let shown = oneLine(String(name))
    return shown.isEmpty ? "unnamed" : shown
}

private func isShown(_ character: Unicode.Scalar) -> Bool {
    switch character.properties.generalCategory {
    case .control, .format, .surrogate, .privateUse, .unassigned, .lineSeparator, .paragraphSeparator: false
    case .spaceSeparator: character == " "
    default: true
    }
}
