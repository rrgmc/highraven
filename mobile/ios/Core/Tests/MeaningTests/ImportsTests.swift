import Foundation
import TestSupport
import Testing

@Test func meaningNeedsOnlyFoundationAndCryptoKit() throws {
    #expect(try modulesImported(by: "Meaning").subtracting(["Foundation", "CryptoKit"]).isEmpty)
}

/// Every text and every day is the same whatever the language, the time zone and the clock of the
/// system. A test cannot change those of its own process, so this looks for what asks for them.
@Test func meaningAsksNothingOfTheSystemsSettings() throws {
    let asks =
        #/
        \b (?: \w*Formatter | Locale | Calendar | DateComponents | formatted | localized\w* | String\(format
        | TimeZone\.(?:current|autoupdatingCurrent|default) ) \b
        /#.wordBoundaryKind(.simple)  // else "a.localizedCompare" is one word
    var found: [String] = []
    for file in files(in: Repository.core.appending(path: "Sources/Meaning"), withExtension: "swift") {
        for line in try String(contentsOf: file, encoding: .utf8).split(whereSeparator: \.isNewline)
        where !line.trimmingPrefix(/\s*/).hasPrefix("//") && line.contains(asks) {
            found.append("\(file.lastPathComponent):\(line.trimmingPrefix(/\s*/))")
        }
    }
    // The values in a filter's form are in the order of the user's language, as on the desktop.
    #expect(found == ["FilterForm.swift:let order = shown(a).localizedCompare(shown(b))"])
}
