/// A place in the strip that shows how a day was spent.
public struct StripPart: Hashable, Sendable {
    public var left: Double
    public var right: Double
    public var spent: Spent
    /// Of a long rest, which is only its duration: how many seconds.
    public var rest: Int?

    public init(left: Double, right: Double, spent: Spent, rest: Int? = nil) {
        self.left = left
        self.right = right
        self.spent = spent
        self.rest = rest
    }
}

/// Of a spell in the strip, in points.
private let leastSpell = 2.0
private let spellGap = 1.0
/// Of a long rest that has no room for its duration.
private let restGap = 6.0

/// Where these spells are in a strip of this width. Each has its share of it, but shows at least. A long rest
/// is cut out, so that the work around it can be seen: `widthOf` is that of its duration as text. With many
/// rests, or on a narrow screen, they are only gaps. No spell may still go on.
public func strip(of spells: [Spell], width: Double, widthOf: (_ seconds: Int) -> Double) -> [StripPart] {
    let rests = spells.filter(\.isLongRest)
    let named = rests.reduce(0) { $0 + widthOf($1.milliseconds / 1000) }
    let hasTimes = named <= width / 2
    let perGap = rests.isEmpty ? 0 : min(restGap, width / 2 / Double(rests.count))
    let room = width - (hasTimes ? named : perGap * Double(rests.count))
    let shown = spells.filter { !$0.isLongRest }.length

    var parts: [StripPart] = []
    var at = 0.0
    var rest = spells[...]
    while let first = rest.first {
        if first.isLongRest {
            let seconds = first.milliseconds / 1000
            let end = at + (hasTimes ? widthOf(seconds) : perGap)
            if hasTimes { parts.append(StripPart(left: at, right: end, spent: first.spent, rest: seconds)) }
            at = end
            rest = rest.dropFirst()
        } else {
            let run = Array(rest.prefix { !$0.isLongRest })
            let end = at + (shown > 0 ? room * Double(run.length) / Double(shown) : room)
            parts += run.placed(from: at, to: end)
            at = end
            rest = rest.dropFirst(run.count)
        }
    }
    return parts
}

extension Spell {
    fileprivate var milliseconds: Int { (to ?? from).milliseconds - from.milliseconds }

    fileprivate var isLongRest: Bool { spent.isRest && milliseconds >= longRest * 1000 }
}

extension [Spell] {
    fileprivate var length: Int { reduce(0) { $0 + $1.milliseconds } }

    fileprivate func placed(from left: Double, to right: Double) -> [StripPart] {
        let least = leastSpell + spellGap
        let places = Swift.max(1, Int((right - left) / least))
        let spells = count > places ? most(of: places) : self
        let whole = spells.length
        let free = Swift.max(0, right - left - Double(spells.count) * least)
        var at = left
        return spells.compactMap { spell in
            let end = at + least + (whole > 0 ? free * Double(spell.milliseconds) / Double(whole) : 0)
            defer { at = end }
            let part = StripPart(left: at, right: Swift.min(end - spellGap, right), spent: spell.spent)
            return part.left < part.right ? part : nil
        }
    }

    /// What took the most of the time in each of so many places.
    private func most(of places: Int) -> [Spell] {
        guard let from = first?.from.milliseconds, let last else { return [] }
        let whole = Swift.max(0, (last.to ?? last.from).milliseconds - from)
        var merged: [Spell] = []
        var next = 0
        for place in 0..<places {
            let begin = from + whole * place / places
            let end = from + whole * (place + 1) / places
            var spent: [Spent: Int] = [:]
            while next < count {
                let spell = self[next]
                let its = (spell.to ?? spell.from).milliseconds
                spent[spell.spent, default: 0] += Swift.max(
                    0, Swift.min(its, end) - Swift.max(spell.from.milliseconds, begin))
                if its > end { break }
                next += 1
            }
            // The first of those that took the same, so that it is always the same one.
            let most = Spent.allCases.reduce(.working) { spent[$1, default: 0] > spent[$0, default: 0] ? $1 : $0 }
            if merged.last?.spent == most {
                merged[merged.count - 1].to = Instant(milliseconds: end)
            } else {
                merged.append(
                    Spell(from: Instant(milliseconds: begin), to: Instant(milliseconds: end), spent: most))
            }
        }
        return merged
    }
}
