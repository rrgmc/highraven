import Foundation

/// What was typed to find sessions (docs/design.md, "Searching"): each of its words has to be in one,
/// in any case. "#123" finds a pull request by its number and only that, and "123" that or any text
/// that has it.
public struct SessionSearch: Hashable, Sendable {
    private struct Term: Hashable {
        var text: Letters
        /// Of a pull request, or 0.
        var number: Int
        var isPull: Bool
    }

    /// As it was typed, without the spaces around it.
    public let text: String
    private let terms: [Term]

    public init(_ text: String = "") {
        self.text = trimmed(text)
        terms = self.text.unicodeScalars.split { $0.isASCII && isSpace($0) }.map { word in
            let isMarked = word.count > 1 && (word.first == "#" || word.first == "!")
            // No more than 32 bits, as the protocol has it.
            let number = max(0, Int(Int32(String(isMarked ? word.dropFirst() : word)) ?? 0))
            return Term(text: Letters(ignoringCase: String(word)), number: number, isPull: isMarked && number > 0)
        }
    }

    public var isEmpty: Bool { terms.isEmpty }

    public func matches(_ session: Session) -> Bool {
        terms.allSatisfy { term in
            (term.number > 0 && session.hasPull(term.number)) || (!term.isPull && session.has(term.text))
        }
    }
}

extension Session {
    fileprivate func hasPull(_ number: Int) -> Bool {
        pulls.contains { $0.number == number } || forge.contains { $0.pulls.contains { $0.number == number } }
    }

    fileprivate func has(_ text: Letters) -> Bool {
        func isIn(_ field: String) -> Bool { Letters(ignoringCase: field).contains(text) }
        return isIn(title) || isIn(originalTitle) || isIn(project) || isIn(machine) || isIn(account) || isIn(agent)
            || isIn(category.name) || isIn(summary) || isIn(attention?.note ?? "") || isIn(cwd) || isIn(Texts.badge(self)) || isIn(needs?.message ?? "")
            || repos.contains { isIn($0.repo) || isIn($0.branch) }
            || pulls.contains { isIn($0.url) }
            || forge.contains { $0.pulls.contains { isIn($0.url) || isIn($0.title) || isIn($0.headBranch) } }
    }
}
