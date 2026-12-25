import Foundation

/// A moment, in UTC, in whole milliseconds: finer parts are cut off, as everywhere in High Raven.
public struct Instant: Hashable, Comparable, Sendable {
    /// Since the beginning of 1970.
    public var milliseconds: Int

    public init(milliseconds: Int) {
        self.milliseconds = milliseconds
    }

    public init(_ date: Date) {
        milliseconds = Int((date.timeIntervalSince1970 * 1000).rounded(.down))
    }

    public static var now: Instant { Instant(Date()) }

    public var date: Date { Date(timeIntervalSince1970: Double(milliseconds) / 1000) }

    public static func < (a: Instant, b: Instant) -> Bool { a.milliseconds < b.milliseconds }

    public func adding(seconds: Int) -> Instant { Instant(milliseconds: milliseconds + seconds * 1000) }

    /// Rounded down.
    public func seconds(to later: Instant) -> Int { floorDivided(later.milliseconds - milliseconds, by: 1000) }
}

extension Instant {
    /// An RFC 3339 time, or nil when it is none. The first moment of 1970 is "not said".
    public init?(text: String) {
        var text = text
        guard let milliseconds = text.withUTF8({ Instant.milliseconds(in: $0) }), milliseconds != 0 else { return nil }
        self.init(milliseconds: milliseconds)
    }

    /// "2026-12-18T10:30:00.000Z", always of the same width.
    public var text: String {
        let ofDay = milliseconds - floorDivided(milliseconds, by: millisecondsOfDay) * millisecondsOfDay
        let seconds = ofDay / 1000
        return "\(LocalDate(dayNumber: floorDivided(milliseconds, by: millisecondsOfDay)))"
            + "T\(digits(seconds / 3600)):\(digits(seconds / 60 % 60)):\(digits(seconds % 60)).\(digits(ofDay % 1000, 3))Z"
    }

    private static func milliseconds(in text: UnsafeBufferPointer<UInt8>) -> Int? {
        var rest = text[...]
        func isNext(_ characters: StaticString) -> Bool {
            guard let next = rest.first else { return false }
            return characters.withUTF8Buffer { $0.contains(next) }
        }
        func take(_ characters: StaticString) -> Bool {
            guard isNext(characters) else { return false }
            rest = rest.dropFirst()
            return true
        }
        guard let year = takeNumber(&rest, digits: 4), take("-"), let month = takeNumber(&rest, digits: 2), take("-"),
            let day = takeNumber(&rest, digits: 2), take("Tt "), let hour = takeNumber(&rest, digits: 2), take(":"),
            let minute = takeNumber(&rest, digits: 2), take(":"), let second = takeNumber(&rest, digits: 2)
        else { return nil }

        var milli = 0
        if take(".") {
            let fraction = rest.prefix(while: isDigit)
            guard !fraction.isEmpty else { return nil }
            rest = rest.dropFirst(fraction.count)
            var first = fraction.prefix(3)
            for _ in 0..<3 { milli = milli * 10 + (first.popFirst().map { Int($0 - UInt8(ascii: "0")) } ?? 0) }
        }

        var offset = 0
        if !take("Zz") {
            let isWest = isNext("-")
            guard take("+-"), let hours = takeNumber(&rest, digits: 2), take(":"),
                let minutes = takeNumber(&rest, digits: 2), hours <= 23, minutes <= 59
            else { return nil }
            offset = (hours * 60 + minutes) * (isWest ? -60 : 60)
        }
        // 60 is a leap second, which the systems' clocks do not have: it reads as the next second.
        guard rest.isEmpty, hour <= 23, minute <= 59, second <= 60,
            let date = LocalDate(year: year, month: month, day: day)
        else { return nil }
        return date.dayNumber * millisecondsOfDay + (hour * 3600 + minute * 60 + second - offset) * 1000 + milli
    }
}

/// For comparing: a time that is not known is before every other.
extension Instant? {
    var orOldest: Instant { self ?? Instant(milliseconds: 0) }
}

/// A day of the calendar, without a time zone.
///
/// Foundation's calendars and formatters ask the system for its language and its settings, so none
/// of them is used in this module.
public struct LocalDate: Hashable, Comparable, Sendable, CustomStringConvertible {
    /// Since the first day of 1970.
    public let dayNumber: Int
    public let year: Int
    /// From 1.
    public let month: Int
    public let day: Int

    init(dayNumber: Int) {
        self.dayNumber = dayNumber
        // Counted from 0000-03-01, so that the day of a leap year is the last one, in 400 years of
        // the same length.
        let days = dayNumber + 719_468
        let era = floorDivided(days, by: 146_097)
        let ofEra = days - era * 146_097
        let yearOfEra = (ofEra - ofEra / 1460 + ofEra / 36_524 - ofEra / 146_096) / 365
        let ofYear = ofEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100)
        let months = (5 * ofYear + 2) / 153
        day = ofYear - (153 * months + 2) / 5 + 1
        month = months < 10 ? months + 3 : months - 9
        year = yearOfEra + era * 400 + (month <= 2 ? 1 : 0)
    }

    /// Nil for one that the calendar does not have.
    public init?(year: Int, month: Int, day: Int) {
        guard (0...9999).contains(year), (1...12).contains(month), (1...31).contains(day) else { return nil }
        let marchYear = month <= 2 ? year - 1 : year
        let era = floorDivided(marchYear, by: 400)
        let yearOfEra = marchYear - era * 400
        let ofYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1
        let ofEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + ofYear
        self.init(dayNumber: era * 146_097 + ofEra - 719_468)
        // The 31st of a shorter month has become a day of the next one.
        guard self.day == day else { return nil }
    }

    /// "2026-12-18", or nil for anything else.
    public init?(text: String) {
        var rest = Array(text.utf8)[...]
        guard rest.count == 10, let year = takeNumber(&rest, digits: 4), rest.popFirst() == UInt8(ascii: "-"),
            let month = takeNumber(&rest, digits: 2), rest.popFirst() == UInt8(ascii: "-"),
            let day = takeNumber(&rest, digits: 2)
        else { return nil }
        self.init(year: year, month: month, day: day)
    }

    public init(_ time: Instant, in zone: TimeZone) {
        self.init(dayNumber: floorDivided(time.localMilliseconds(in: zone), by: millisecondsOfDay))
    }

    public static func < (a: LocalDate, b: LocalDate) -> Bool { a.dayNumber < b.dayNumber }

    public func adding(days: Int) -> LocalDate { LocalDate(dayNumber: dayNumber + days) }

    /// Its first moment in the zone.
    func start(in zone: TimeZone) -> Instant {
        let ifUTC = Instant(milliseconds: dayNumber * millisecondsOfDay)
        // The offset at midnight there, which can be another one than at midnight in UTC.
        let near = ifUTC.adding(seconds: -zone.secondsFromGMT(for: ifUTC.date))
        let start = ifUTC.adding(seconds: -zone.secondsFromGMT(for: near.date))
        // In a few zones the clock goes from 00:00 to 01:00 on some days.
        return LocalDate(start, in: zone) < self ? near : start
    }

    /// From 0, a Monday.
    var weekday: Int { dayNumber + 3 - floorDivided(dayNumber + 3, by: 7) * 7 }

    /// "2026-12-18"
    public var description: String { "\(digits(year, 4))-\(digits(month))-\(digits(day))" }
}

extension Instant {
    /// What the clock and the calendar of the zone show, as if it were UTC.
    fileprivate func localMilliseconds(in zone: TimeZone) -> Int {
        milliseconds + zone.secondsFromGMT(for: date) * 1000
    }

    /// Of the day in that zone.
    func minuteOfDay(in zone: TimeZone) -> Int {
        let local = localMilliseconds(in: zone)
        return (local - floorDivided(local, by: millisecondsOfDay) * millisecondsOfDay) / 60_000
    }
}

private let millisecondsOfDay = 86_400_000

func floorDivided(_ number: Int, by divisor: Int) -> Int {
    number >= 0 ? number / divisor : -((-number + divisor - 1) / divisor)
}

/// With zeros before it: "07".
func digits(_ number: Int, _ width: Int = 2) -> String {
    let text = String(number)
    return String(repeating: "0", count: max(0, width - text.count)) + text
}

/// Exactly so many digits, from the front of the text.
private func takeNumber<Text: RandomAccessCollection<UInt8>>(_ text: inout Text, digits: Int) -> Int?
where Text.SubSequence == Text {
    let number = text.prefix(digits)
    guard number.count == digits, number.allSatisfy(isDigit) else { return nil }
    text = text.dropFirst(digits)
    return number.reduce(0) { $0 * 10 + Int($1 - UInt8(ascii: "0")) }
}
