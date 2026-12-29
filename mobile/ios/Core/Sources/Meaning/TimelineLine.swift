import Foundation

/// Something that happened in a turn, in a line under it.
public struct TimelineLine: Hashable, Sendable {
    public enum Kind: String, Sendable {
        case summary, failure, steps, pull, tag, need, notice, compact, more
    }

    public var kind: Kind
    public var text: String
    /// Of a pull request.
    public var link = ""
}

/// Under a turn.
private let mostLines = 6

extension SessionTurn {
    /// What happened in it, the most telling first.
    func lines(in zone: TimeZone) -> [TimelineLine] {
        /// A line for each text, with how often it was, in the order of the first ones.
        func counted(_ kinds: (Activity) -> TimelineLine.Kind?) -> [TimelineLine] {
            var lines: [(line: TimelineLine, count: Int)] = []
            for entry in entries {
                guard let kind = kinds(entry) else { continue }
                let line = TimelineLine(kind: kind, text: oneLine(entry.lineText(in: zone)), link: entry.pull)
                if let same = lines.firstIndex(where: { $0.line.kind == kind && $0.line.text == line.text }) {
                    lines[same].count += 1
                } else {
                    lines.append((line, 1))
                }
            }
            return lines.map { line, count in
                count == 1
                    ? line : TimelineLine(kind: line.kind, text: Texts.times(line.text, count), link: line.link)
            }
        }

        var lines: [TimelineLine] = []
        // The newest one says what the ones before it said.
        if let summary = entries.last(where: { $0.kind == .summary }) {
            lines.append(TimelineLine(kind: .summary, text: oneLine(summary.summary)))
        }
        lines += counted { $0.kind == .need && $0.failure != nil ? .failure : nil }
        let steps = entries.flatMap(\.steps)
        if !steps.isEmpty { lines.append(TimelineLine(kind: .steps, text: oneLine(Texts.steps(steps)))) }
        lines += counted { $0.kind == .pull ? .pull : $0.kind == .tag ? .tag : nil }
        lines += counted { $0.kind == .need && $0.failure == nil ? .need : nil }
        lines += counted { $0.kind == .notice && !toldByTheTurn.contains($0.detail) ? .notice : nil }
        lines += counted { $0.kind == .compact ? .compact : nil }

        if lines.count <= mostLines { return lines }
        let shown = lines.prefix(mostLines - 1)
        return shown + [TimelineLine(kind: .more, text: Texts.more(lines.count - shown.count))]
    }
}

/// The notices of what the turn says itself.
private let toldByTheTurn: Set = ["needs_input", "may_need_input", "error", "stuck", "turn_finished"]

extension Activity {
    fileprivate func lineText(in zone: TimeZone) -> String {
        guard kind == .notice else { return Texts.activity(self, in: zone) }
        return [NoticeText.state(kind: detail, reason: reason), Texts.reason(status)].filter { !$0.isEmpty }.joined(
            separator: ": ")
    }
}
