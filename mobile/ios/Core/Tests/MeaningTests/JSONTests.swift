import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct JSONTests {
    @Test func numbersAsTheDesktopReadsThem() {
        let numbers = json(
            #"{"whole": 3.0, "part": 3.5, "text": "3", "large": 5000000000, "flag": "true", "huge": 1e300}"#)
        #expect(["whole", "part", "text", "large", "huge"].map(numbers.integer) == [3, 0, 0, 5_000_000_000, 0])
        #expect(numbers.int("large") == 0)
        #expect(!numbers.flag("flag"))
    }

    @Test(arguments: [
        "", "[1]", "{", "{} x", #"{"a"}"#, #"{"a":}"#, #"{"a":1,}"#, #"{"a":[1 2]}"#, #"{"a":"b}"#, #"{"a":"\"#,
        #"{"a":"\u12"}"#, #"{"a":"\x"}"#, #"{"a":tru}"#, #"{"a":-}"#, #"{"a":1-2}"#, "null",
    ])
    func whatIsNoObject(_ text: String) {
        #expect(jsonObject(of: text) == nil)
        #expect(jsonObject(of: Data(text.utf8)) == nil)
    }

    @Test func escapes() {
        let text = #"{"a": "\"\\\/\b\f\n\r\t\u00e9\ud83d\udc26é🐦"}"#
        #expect(json(text).text("a") == "\"\\/\u{8}\u{c}\n\r\té🐦é🐦")
        // Half an emoji, which a cut text can have, never loses the rest.
        for half in [#"\ud83d"#, #"\udc26"#, #"\ud83d\n"#, #"\ud83d\u0041"#] {
            #expect(json(#"{"a": "\#(half)", "b": 1}"#).integer("b") == 1, "\(half)")
        }
        #expect(json(#"{"a": "x\ud83d\u0041"}"#).text("a") == "x\u{fffd}A")
    }

    @Test func whatIsWrittenIsReadTheSame() {
        let all = json(
            #"{"z": null, "b": [true, false, [], {}], "n": [0, -7, 2.5, 1e-7, 9223372036854775807, 1e400], "t": "a\"\\\u0001\n/é🐦"}"#
        )
        #expect(jsonObject(of: all.jsonText) == all)
        // Qt sorts the keys too, so the same settings are the same text.
        #expect(json(#"{"b": 1, "a": {"d": "x", "c": []}}"#).jsonText == #"{"a":{"c":[],"d":"x"},"b":1}"#)
        #expect(json(#"{"a": 1, "a": 2}"#).integer("a") == 2)
    }

    /// Far more than any answer has. It must not end the app.
    @Test func onlySoDeep() {
        func nested(_ depth: Int) -> String {
            #"{"a":"# + String(repeating: "[", count: depth) + String(repeating: "]", count: depth) + "}"
        }
        #expect(jsonObject(of: nested(150)) != nil)
        #expect(jsonObject(of: nested(100_000)) == nil)
    }
}
