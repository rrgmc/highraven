import Board
import Foundation
import Meaning

// What a view of the hours says. The sentences are those of the Android app.

/// "6 h 5 min worked": of the whole day, as the settings count.
func totalText(_ day: HoursDay, _ count: HoursCount) -> String {
    "\(Texts.duration(seconds: day.counted)) \(count.waiting ? "worked or waiting" : "worked")"
}

/// The day that shows. An old answer that was today's names its day, once it is another day here.
func dayText(
    _ day: LocalDate?, _ loaded: LoadedHours, _ days: KnownDays?, isOld: Bool, now: Instant, in zone: TimeZone
) -> String {
    guard let shown = day ?? loaded.day?.day ?? days?.today else { return "Today" }
    let isOver = isOld && loaded.at.map { LocalDate($0, in: zone) != LocalDate(now, in: zone) } ?? false
    // One on which it is neither today nor yesterday.
    let another = shown.adding(days: 2)
    return Texts.day(shown, today: isOver ? another : loaded.day?.today ?? days?.today ?? another)
}

extension LoadedHours.Failure {
    func text(_ name: String) -> String {
        switch self {
        case .refused: "\(name) could not give the hours."
        case .noAnswer: "\(name) did not answer for the hours."
        }
    }
}

/// Every time of a session in an hour, and which of them count: a setting never hides a number. As the
/// desktop's tooltip has it.
func timeTexts(of one: HourSession, _ count: HoursCount) -> [String] {
    func text(_ seconds: Int) -> String { Texts.duration(seconds: seconds) }
    func text(_ seconds: Int, counts: Bool) -> String { "\(text(seconds)), \(counts ? "counted" : "not counted")" }
    let times = one.times
    let alone = "while only subagents or its own tasks ran"
    var texts = ["Counted: \(text(one.counted))"]
    if times.background > 0 && !count.background {
        texts.append(
            "Working: \(text(times.worked)), of it \(text(times.worked - times.background)) counted, "
                + "and \(text(times.background)) \(alone), not counted")
    } else if times.background > 0 {
        texts.append("Working: \(text(times.worked, counts: true)), of it \(text(times.background)) \(alone)")
    } else {
        texts.append("Working: \(text(times.worked, counts: true))")
    }
    // A time that is not there says nothing.
    if times.waiting > 0 {
        let limit = count.waiting && count.longestWait != .zero ? count.longestWait.components.seconds : nil
        texts.append(
            "Waiting for my answer: \(text(times.waiting, counts: count.waiting))"
                + (limit.map { ", a wait for \(text(Int($0))) at most" } ?? ""))
    }
    if times.idle > 0 { texts.append("Idle: \(text(times.idle, counts: false))") }
    return texts
}
