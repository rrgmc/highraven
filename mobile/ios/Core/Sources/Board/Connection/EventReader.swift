import Foundation

/// One event of a stream.
public struct ServerEvent: Hashable, Sendable {
    public var name: String
    public var data: String
    /// The last one that the stream has given, with this event or before it; empty for none.
    public var id: String

    public init(name: String, data: String, id: String = "") {
        self.name = name
        self.data = data
        self.id = id
    }
}

/// Reads server-sent events from bytes that come one by one. One for each connection.
struct EventReader {
    /// An event is longer than anything that a collector sends.
    struct TooLong: Error {}

    private let longest: Int
    private var line: [UInt8] = []
    private var isFirstLine = true
    private var hasEndedInCR = false  // a line feed that follows belongs to it

    private var name = ""
    private var data: [UInt8]?
    private var id = ""

    init(longest: Int = 16 * 1024 * 1024) {
        self.longest = longest
    }

    /// The event that this byte completes.
    mutating func read(_ byte: UInt8) throws -> ServerEvent? {
        let isSecondOfTwo = hasEndedInCR && byte == UInt8(ascii: "\n")
        hasEndedInCR = byte == UInt8(ascii: "\r")
        if isSecondOfTwo { return nil }
        if byte == UInt8(ascii: "\r") || byte == UInt8(ascii: "\n") {
            defer { line.removeAll(keepingCapacity: line.count < 64 * 1024) }
            return takeLine()
        }
        line.append(byte)
        if line.count + (data?.count ?? 0) > longest { throw TooLong() }
        return nil
    }

    private mutating func takeLine() -> ServerEvent? {
        var line = line[...]
        if isFirstLine && line.starts(with: [0xef, 0xbb, 0xbf]) { line = line.dropFirst(3) }
        isFirstLine = false
        if line.isEmpty { return finish() }
        let colon = line.firstIndex(of: UInt8(ascii: ":")) ?? line.endIndex
        var value = line[colon...].dropFirst()
        if value.first == UInt8(ascii: " ") { value = value.dropFirst() }
        switch String(decoding: line[..<colon], as: UTF8.self) {  // nothing before it is a comment
        case "event": name = String(decoding: value, as: UTF8.self)
        case "data": data = data.map { $0 + [UInt8(ascii: "\n")] + value } ?? Array(value)
        case "id": if !value.contains(0) { id = String(decoding: value, as: UTF8.self) }
        default: break
        }
        return nil
    }

    private mutating func finish() -> ServerEvent? {
        defer {
            name = ""
            data = nil
        }
        return data.map {
            ServerEvent(name: name.isEmpty ? "message" : name, data: String(decoding: $0, as: UTF8.self), id: id)
        }
    }
}
