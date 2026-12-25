import Foundation
import Meaning

/// One case of a file, whose name a test that fails shows.
public struct SharedCase: Sendable, CustomStringConvertible {
    public let name: String
    public let input: JSONObject
    public let expected: JSON

    public var description: String { name }

    /// Where the two differ first, such as "list[1].count: 2, expected 3". They have to be equal as a
    /// whole. Nil when they are.
    public func difference(to actual: JSON) -> String? {
        differenceBetween(expected, actual).map { "the case \"\(name)\": \($0.trimmingPrefix(/[.:]\ ?/))" }
    }
}

/// The folder `tests/cases` of the repository, whose files the C++ and the Android tests run too.
public enum SharedCases {
    public static let folder = Repository.folder.appending(path: "tests/cases")

    /// Every file of cases, those of the folder `mobile` too.
    public static func files() -> [URL] {
        TestSupport.files(in: folder, withExtension: "json")
    }

    /// Every case of a file whose inputs all have `keys`, and may have `optional`, and nothing else.
    public static func of(_ file: String, keys: Set<String>, optional: Set<String> = []) throws -> [SharedCase] {
        try read(file) { try check($0, keys, optional) }
    }

    /// The same for a file whose inputs have keys that depend on what `selector` says.
    public static func of(
        _ file: String, by selector: String, keys: [String: Set<String>], optional: [String: Set<String>] = [:]
    ) throws -> [SharedCase] {
        try read(file) { input in
            let value = input.text(selector)
            guard let keys = keys[value] else { throw WrongCase("no \"\(selector)\" is called \"\(value)\"") }
            try check(input, keys.union([selector]), optional[value, default: []])
        }
    }

    private static func read(_ file: String, checkInput: (JSONObject) throws -> Void) throws -> [SharedCase] {
        guard let content = jsonObject(of: try Data(contentsOf: folder.appending(path: file))) else {
            throw WrongCase("\(file) is no JSON object")
        }
        try check(content, ["cases"], ["about"])
        var names: Set<String> = []
        let cases = try content.objects("cases").map { one in
            let name = one.text("name")
            do {
                try check(one, ["name", "input", "expected"], ["why"])
                guard !name.isEmpty, names.insert(name).inserted else {
                    throw WrongCase("it needs a name of its own")
                }
                guard let input = one.objectOrNil("input") else { throw WrongCase("its input is no object") }
                try checkInput(input)
                return SharedCase(name: name, input: input, expected: one["expected"] ?? .null)
            } catch let wrong as WrongCase {
                throw WrongCase("\(file), the case \"\(name)\": \(wrong)")
            }
        }
        if cases.isEmpty { throw WrongCase("\(file) has no case") }
        return cases
    }

    private static func check(_ json: JSONObject, _ keys: Set<String>, _ optional: Set<String> = []) throws {
        let missing = keys.subtracting(json.keys)
        let unknown = Set(json.keys).subtracting(keys).subtracting(optional)
        if !missing.isEmpty { throw WrongCase("\(missing.sorted()) is missing") }
        if !unknown.isEmpty { throw WrongCase("\(unknown.sorted()) is not known") }
    }
}

private struct WrongCase: Error, CustomStringConvertible {
    let description: String

    init(_ description: String) {
        self.description = description
    }
}

private func differenceBetween(_ expected: JSON?, _ actual: JSON?) -> String? {
    if expected == actual { return nil }
    if case .object(let expected) = expected, case .object(let actual) = actual {
        return Set(expected.keys).union(actual.keys).sorted().lazy.compactMap { key in
            differenceBetween(expected[key], actual[key]).map { ".\(key)\($0)" }
        }.first
    }
    if case .list(let expected) = expected, case .list(let actual) = actual {
        return (0..<max(expected.count, actual.count)).lazy.compactMap { index in
            differenceBetween(expected.dropFirst(index).first, actual.dropFirst(index).first).map { "[\(index)]\($0)" }
        }.first
    }
    return ": \(actual?.description ?? "nothing"), expected \(expected?.description ?? "nothing")"
}
