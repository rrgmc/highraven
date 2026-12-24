import Board
import Foundation
import Meaning
import Testing

@testable import HighRaven

@Suite struct WordsTests {
    private let target = PairingTarget(addresses: [Address(host: "192.0.2.10", port: 47611)], name: "Home")
    private let now = Instant(milliseconds: 1_796_126_400_000)

    @Test func everyFailureSaysWhatToDo() {
        let texts = PairingFailure.allCases.map { $0.words(for: target) }
        #expect(Set(texts).count == texts.count)
        #expect(PairingFailure.unreachable.words(for: target).contains("192.0.2.10:47611"))
    }

    @Test func everyTroubleOfTheConnectionIsSaid() throws {
        func words(_ link: LinkState) -> String? { link.words(for: "Home", now: now, in: .gmt) }
        #expect(words(.connected) == nil)
        #expect(words(.closed) == nil)
        let next = NamedCollector(name: "Laptop", fingerprint: Fingerprint(publicKey: Data()))
        let links: [LinkState] =
            [.trying(since: now, nil), .removed, .moved(to: nil), .moved(to: next), .tokenLost]
            + Trouble.allCases.map { .trying(since: now, $0) }
        let texts = try links.map { try #require(words($0)) }
        #expect(Set(texts).count == texts.count)
        for text in texts { #expect(text.contains("Home")) }
        #expect(words(.paused(since: now))?.hasPrefix("Paused since") == true)
    }

    @Test func everyAnswerAboutUpdatesIsSaid() {
        let release = Release(version: "1.4.0", link: "https://example.com/r")
        func words(_ answer: UpdateAnswer) -> String? { UpdateState(current: "1.3.0", answer: answer).answerWords }
        let texts = [UpdateAnswer.asking, .latest, .failed].compactMap(words)
        #expect(Set(texts).count == 3)
        #expect(words(.none) == nil)
        #expect(UpdateState(current: "1.3.0").versionWords.contains("1.3.0"))
        #expect(release.words.contains("1.4.0"))
    }

    /// The system asks about the local network once. After a no, only these words help.
    @Test func whereToAllowTheLocalNetworkIsSaid() {
        let place = "Settings > Privacy & Security > Local Network"
        #expect(PairingFailure.unreachable.words(for: target).contains(place))
        #expect(
            LinkState.trying(since: now, .notAllowed).words(for: "Home", now: now, in: .gmt)?.contains(place) == true)
    }
}
