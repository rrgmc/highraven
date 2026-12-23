import Foundation
import Meaning
import Testing

@testable import Board

/// Every app and every web page may open one here, so it is a wish and no more.
@Suite struct OpenedLinkTests {
    @Test(arguments: [
        "highraven:session/claude:01ab", "highraven:session/claude%3A01ab", "HighRaven:Session/claude:01ab",
    ])
    func opensASession(_ link: String) { #expect(OpenedLink(link) == .session("claude:01ab")) }

    @Test(arguments: [
        "highraven:session/", "highraven:session/%20", "highraven:session/a%0Ab", "highraven:session/a%00",
        "highraven:session/a%C2%85b", "highraven:session/a%zz", "highraven:session/a%ff", "highraven:session/..",
        "highraven:session/%2E%2e", "highraven:session/.", "highraven:session", "highraven:sessions/a",
        "highraven://session/a", "highraven:archive/a", "highraven:", "other:session/a",
        "https://example.com/session/a",
        "highraven:session/" + String(repeating: "a", count: 501), "", " highraven:session/a",
    ])
    func nothingElseDoesAnything(_ link: String) { #expect(OpenedLink(link) == .nothing) }

    /// An ID is one part of a path, whatever is in it, so that it leads to no other request.
    @Test func whatIsInAnIdLeadsNowhereElse() throws {
        for (link, path) in [
            ("highraven:session/..%2Fmachines", "/sessions/..%2Fmachines"),
            ("highraven:session/a?archived=1#x", "/sessions/a%3Farchived%3D1%23x"),
            ("highraven:session/a/history", "/sessions/a%2Fhistory"),
        ] {
            guard case .session(let id) = OpenedLink(link) else {
                Issue.record("\(link) opens no session")
                continue
            }
            let url = try #require(Address(host: "192.0.2.1", port: usualPort).url(path: ["sessions", id]))
            #expect(url.absoluteString == "https://192.0.2.1:\(usualPort)\(path)")
        }
    }

    @Test func aCodeIsStillOne() {
        #expect(OpenedLink("highraven:pair?v=99999") == .otherVersion)
        #expect(OpenedLink("highraven:pair?v=1") == .nothing)
    }
}
