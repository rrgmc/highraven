import Foundation
import Meaning

/// A changed copy of a value.
public func changed<Value>(_ value: Value, _ change: (inout Value) -> Void) -> Value {
    var value = value
    change(&value)
    return value
}

/// The JSON object that a test wrote down.
public func json(_ text: String) -> JSONObject {
    guard let json = jsonObject(of: text) else { preconditionFailure("this is no JSON object: \(text)") }
    return json
}

public func time(_ text: String) -> Instant {
    guard let time = Instant(text: text) else { preconditionFailure("this is no time: \(text)") }
    return time
}

public func day(_ text: String) -> LocalDate {
    guard let day = LocalDate(text: text) else { preconditionFailure("this is no day: \(text)") }
    return day
}

/// The place of "+05:45", or of a name such as "Asia/Kathmandu".
public func zone(_ text: String) -> TimeZone {
    let parts = text.dropFirst().split(separator: ":").compactMap { Int($0) }
    if parts.count == 2, let sign = ["+": 60, "-": -60][text.prefix(1)],
        let zone = TimeZone(secondsFromGMT: (parts[0] * 60 + parts[1]) * sign)
    {
        return zone
    }
    guard let zone = TimeZone(identifier: text) else { preconditionFailure("this is no time zone: \(text)") }
    return zone
}
