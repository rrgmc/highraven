import Foundation

// Reading and writing JSON as src/protocol/Json.h does: a key that is missing, or whose value is of
// another type, says nothing, and what says nothing is not written. So one odd value never loses
// the session that has it.

/// A value of JSON, as it was read. What a version does not know can so be written back.
public enum JSON: Hashable, Sendable {
    case null
    case bool(Bool)
    /// One that is written without a fraction or an exponent.
    case integer(Int)
    case number(Double)
    case text(String)
    case list([JSON])
    case object(JSONObject)
}

public typealias JSONObject = [String: JSON]

/// Nil for a text that is not a JSON object.
///
/// It is read by hand, as `JSONSerialization` refuses the whole text for one half of an emoji
/// ("\ud83d"), which a cut title can have, and which the desktop and Android read.
public func jsonObject(of text: String) -> JSONObject? {
    var text = text
    return text.withUTF8 { JSONReader.object(in: $0) }
}

/// The same for the bytes of an answer, in UTF-8.
public func jsonObject(of data: Data) -> JSONObject? {
    data.withUnsafeBytes { bytes in bytes.withMemoryRebound(to: UInt8.self) { JSONReader.object(in: $0) } }
}

extension JSON: CustomStringConvertible {
    /// As it is written, in one line. The keys are in the order of their letters, as on the desktop.
    public var description: String {
        var text = ""
        write(to: &text)
        return text
    }

    private func write(to text: inout String) {
        switch self {
        case .null: text += "null"
        case .bool(let value): text += value ? "true" : "false"
        case .integer(let value): text += String(value)
        case .number(let value): text += value.description
        case .text(let value): JSON.write(value, to: &text)
        case .list(let values):
            text += "["
            for (index, value) in values.enumerated() {
                if index > 0 { text += "," }
                value.write(to: &text)
            }
            text += "]"
        case .object(let values):
            text += "{"
            for (index, key) in values.keys.sorted().enumerated() {
                if index > 0 { text += "," }
                JSON.write(key, to: &text)
                text += ":"
                values[key]?.write(to: &text)
            }
            text += "}"
        }
    }

    private static func write(_ value: String, to text: inout String) {
        text += "\""
        if value.utf8.contains(where: { $0 < 0x20 || $0 == UInt8(ascii: "\"") || $0 == UInt8(ascii: "\\") }) {
            for scalar in value.unicodeScalars {
                switch scalar {
                case "\"": text += "\\\""
                case "\\": text += "\\\\"
                case "\n": text += "\\n"
                case "\r": text += "\\r"
                case "\t": text += "\\t"
                case "\0"..<" ": text += "\\u00" + hexText([UInt8(scalar.value)])
                default: text.unicodeScalars.append(scalar)
                }
            }
        } else {
            text += value
        }
        text += "\""
    }
}

extension JSON {
    fileprivate var integerOrNil: Int? {
        switch self {
        case .integer(let value): value
        // Up to the largest number for which a double holds every whole one.
        case .number(let value) where value.rounded() == value && abs(value) <= 0x1p53: Int(value)
        default: nil
        }
    }
}

extension [String: JSON] {
    /// As it is written, in one line.
    public var jsonText: String { JSON.object(self).description }

    /// Empty when there is none.
    public func text(_ key: String) -> String {
        if case .text(let value) = self[key] { value } else { "" }
    }

    /// Nil also for a number that is not whole.
    public func integerOrNil(_ key: String) -> Int? { self[key]?.integerOrNil }

    public func integer(_ key: String) -> Int { integerOrNil(key) ?? 0 }

    /// The same, and 0 for one that needs more than 32 bits.
    public func int(_ key: String) -> Int { integerOrNil(key).flatMap(Int32.init(exactly:)).map(Int.init) ?? 0 }

    public func flagOrNil(_ key: String) -> Bool? {
        if case .bool(let value) = self[key] { value } else { nil }
    }

    public func flag(_ key: String) -> Bool { flagOrNil(key) ?? false }

    public func time(_ key: String) -> Instant? {
        if case .text(let value) = self[key] { Instant(text: value) } else { nil }
    }

    public func objectOrNil(_ key: String) -> JSONObject? {
        if case .object(let value) = self[key] { value } else { nil }
    }

    /// Empty when there is none.
    public func object(_ key: String) -> JSONObject { objectOrNil(key) ?? [:] }

    /// The values of a list. One that is no object is read as an empty one.
    public func objects(_ key: String) -> [JSONObject] {
        guard case .list(let values) = self[key] else { return [] }
        return values.map { if case .object(let value) = $0 { value } else { [:] } }
    }

    /// The whole numbers of a list, without what is none.
    public func integers(_ key: String) -> [Int] {
        guard case .list(let values) = self[key] else { return [] }
        return values.compactMap(\.integerOrNil)
    }

    /// The texts of a list, without what is none.
    public func texts(_ key: String) -> [String] {
        guard case .list(let values) = self[key] else { return [] }
        return values.compactMap { if case .text(let value) = $0 { value } else { nil } }
    }

    /// Nil for a name that only a newer version knows. Names are compared letter by letter.
    func named<Name: RawRepresentable<String>>(_ key: String) -> Name? { Name(rawValue: text(key)) }

    // Each of these writes nothing for a value that says nothing.

    mutating func say(_ key: String, _ value: String) {
        if !value.isEmpty { self[key] = .text(value) }
    }

    mutating func say(_ key: String, _ value: Instant?) {
        if let value { self[key] = .text(value.text) }
    }

    mutating func say(_ key: String, _ value: Int) {
        if value != 0 { self[key] = .integer(value) }
    }

    mutating func say(_ key: String, _ value: Bool) {
        if value { self[key] = .bool(true) }
    }

    mutating func say(_ key: String, _ values: [JSONObject]) {
        if !values.isEmpty { self[key] = .list(values.map(JSON.object)) }
    }

    mutating func say(_ key: String, _ values: [String]) {
        if !values.isEmpty { self[key] = .texts(values) }
    }
}

extension JSON {
    static func texts(_ values: [String]) -> JSON { .list(values.map(JSON.text)) }
}

/// It takes what the desktop takes, and is not strict about how a number or a text is written.
private struct JSONReader {
    private struct Malformed: Error {}

    /// More than any answer has, and little enough for the stack of any thread.
    private static let deepest = 200

    private let bytes: UnsafeBufferPointer<UInt8>
    private var at = 0

    static func object(in bytes: UnsafeBufferPointer<UInt8>) -> JSONObject? {
        var reader = JSONReader(bytes: bytes)
        guard case .object(let object) = try? reader.value(depth: 0), reader.next() == nil else { return nil }
        return object
    }

    private init(bytes: UnsafeBufferPointer<UInt8>) {
        self.bytes = bytes
    }

    /// The next one that is no white space, which stays where it is.
    private mutating func next() -> UInt8? {
        while at < bytes.count {
            switch bytes[at] {
            case 0x20, 0x09, 0x0a, 0x0d: at += 1
            case let byte: return byte
            }
        }
        return nil
    }

    private mutating func take(_ character: Unicode.Scalar) throws(Malformed) {
        guard next() == UInt8(ascii: character) else { throw Malformed() }
        at += 1
    }

    private mutating func value(depth: Int) throws(Malformed) -> JSON {
        guard depth <= Self.deepest else { throw Malformed() }
        guard let first = next() else { throw Malformed() }
        switch first {
        case UInt8(ascii: "{"): return .object(try object(depth: depth))
        case UInt8(ascii: "["): return .list(try list(depth: depth))
        case UInt8(ascii: "\""): return .text(try text())
        case UInt8(ascii: "t"): return try word("true", .bool(true))
        case UInt8(ascii: "f"): return try word("false", .bool(false))
        case UInt8(ascii: "n"): return try word("null", .null)
        case UInt8(ascii: "-"), UInt8(ascii: "0")...UInt8(ascii: "9"): return try number()
        default: throw Malformed()
        }
    }

    private mutating func object(depth: Int) throws(Malformed) -> JSONObject {
        try take("{")
        var pairs: [(String, JSON)] = []
        if next() == UInt8(ascii: "}") {
            at += 1
            return [:]
        }
        while true {
            guard next() == UInt8(ascii: "\"") else { throw Malformed() }
            let key = try text()
            try take(":")
            pairs.append((key, try value(depth: depth + 1)))
            if next() == UInt8(ascii: "}") { break }
            try take(",")
        }
        at += 1
        // Of a key that is there twice the last one counts, as on the desktop.
        return JSONObject(pairs, uniquingKeysWith: { $1 })
    }

    private mutating func list(depth: Int) throws(Malformed) -> [JSON] {
        try take("[")
        var values: [JSON] = []
        if next() == UInt8(ascii: "]") {
            at += 1
            return values
        }
        while true {
            values.append(try value(depth: depth + 1))
            if next() == UInt8(ascii: "]") { break }
            try take(",")
        }
        at += 1
        return values
    }

    private mutating func word(_ word: StaticString, _ value: JSON) throws(Malformed) -> JSON {
        let end = at + word.utf8CodeUnitCount
        guard end <= bytes.count, (at..<end).allSatisfy({ bytes[$0] == word.utf8Start[$0 - at] }) else {
            throw Malformed()
        }
        at = end
        return value
    }

    private mutating func number() throws(Malformed) -> JSON {
        let start = at
        while at < bytes.count, isDigit(bytes[at]) || "+-.eE".utf8.contains(bytes[at]) { at += 1 }
        let text = String(decoding: bytes[start..<at], as: UTF8.self)
        if let value = Int(text) { return .integer(value) }
        guard let value = Double(text) else { throw Malformed() }
        // One that is too large could not be written again.
        return .number(max(-Double.greatestFiniteMagnitude, min(value, .greatestFiniteMagnitude)))
    }

    private mutating func text() throws(Malformed) -> String {
        at += 1
        let start = at
        while at < bytes.count, bytes[at] != UInt8(ascii: "\"") {
            guard bytes[at] != UInt8(ascii: "\\") else { return try escapedText(from: start) }
            at += 1
        }
        guard at < bytes.count else { throw Malformed() }
        at += 1
        return String(decoding: bytes[start..<(at - 1)], as: UTF8.self)
    }

    /// One whose first escape is where the reader is.
    private mutating func escapedText(from start: Int) throws(Malformed) -> String {
        var text = Array(bytes[start..<at])
        while at < bytes.count, bytes[at] != UInt8(ascii: "\"") {
            guard bytes[at] == UInt8(ascii: "\\") else {
                text.append(bytes[at])
                at += 1
                continue
            }
            guard at + 1 < bytes.count else { throw Malformed() }
            let escaped = bytes[at + 1]
            at += 2
            switch escaped {
            case UInt8(ascii: "\""), UInt8(ascii: "\\"), UInt8(ascii: "/"): text.append(escaped)
            case UInt8(ascii: "b"): text.append(0x08)
            case UInt8(ascii: "f"): text.append(0x0c)
            case UInt8(ascii: "n"): text.append(0x0a)
            case UInt8(ascii: "r"): text.append(0x0d)
            case UInt8(ascii: "t"): text.append(0x09)
            case UInt8(ascii: "u"): text.append(contentsOf: String(try escapedCharacter()).utf8)
            default: throw Malformed()
            }
        }
        guard at < bytes.count else { throw Malformed() }
        at += 1
        return String(decoding: text, as: UTF8.self)
    }

    /// After "\u": also two of them, for a character that takes two. A half alone reads as "\u{fffd}".
    private mutating func escapedCharacter() throws(Malformed) -> Unicode.Scalar {
        let first = try fourDigits()
        if UTF16.isLeadSurrogate(first), at + 1 < bytes.count, bytes[at] == UInt8(ascii: "\\"),
            bytes[at + 1] == UInt8(ascii: "u")
        {
            let before = at
            at += 2
            let second = try fourDigits()
            if UTF16.isTrailSurrogate(second) {
                return UTF16.decode(UTF16.EncodedScalar([first, second]))
            }
            at = before
        }
        return Unicode.Scalar(first) ?? "\u{fffd}"
    }

    private mutating func fourDigits() throws(Malformed) -> UInt16 {
        guard at + 4 <= bytes.count else { throw Malformed() }
        var value: UInt16 = 0
        for byte in bytes[at..<(at + 4)] {
            guard let digit = hexDigit(byte) else { throw Malformed() }
            value = value << 4 | UInt16(digit)
        }
        at += 4
        return value
    }
}
