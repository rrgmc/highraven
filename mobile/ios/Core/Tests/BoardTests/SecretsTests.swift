import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

@Suite struct SecretsTests {
    /// Whoever adds a log has to say here what may be in it.
    @Test func theAppWritesNoLog() throws {
        let writes = /\b(?:Logger|OSLog|os_log|NSLog|print|debugPrint|dump|fputs|fatalError)\s*\(|FileHandle\.standard/
        let ios = Repository.core.deletingLastPathComponent()
        let folders = [Repository.core.appending(path: "Sources"), ios.appending(path: "HighRaven")]
        let all = folders.flatMap { files(in: $0, withExtension: "swift") }
        #expect(all.count > 40)
        for file in all {
            let text = try String(contentsOf: file, encoding: .utf8)
            #expect(!text.contains(writes), "\(file.lastPathComponent)")
        }
    }

    @Test func aTokenNeverShowsItself() {
        let new = newlyPaired("5", "Home")
        let entry = PairedCollector(fingerprint: new.fingerprint, name: "Home", addresses: [], token: new.token)
        var dumped = ""
        dump(entry, to: &dumped)
        dump(new, to: &dumped)
        let secret = new.token.text
        for text in ["\(new.token)", "\(new)", String(reflecting: entry), "\(entry)", dumped] {
            #expect(!text.contains(secret))
        }
    }
}
