import Meaning
import TestSupport
import Testing

@Suite struct LinkCases: CasesSuite {
    static let file = "link.json"
    private static let kinds: [String: LinkKind] = [
        "web": .web, "app": .app, "local": .local, "pull_request": .pullRequest, "tag": .tag,
    ]

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, by: "kind", keys: kinds.mapValues { _ in ["link"] })
    }

    @Test(arguments: try cases())
    func opensOnlyKnownLinks(_ one: SharedCase) throws {
        let kind = try #require(Self.kinds[one.input.text("kind")])
        one.expect(.bool(mayOpen(kind, one.input.text("link"))))
    }
}

@Suite struct CheckLinkCases: CasesSuite {
    static let file = "mobile/check_link.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["link"]) }

    @Test(arguments: try cases())
    func opensOnlyWebPages(_ one: SharedCase) { one.expect(.bool(mayOpen(.check, one.input.text("link")))) }
}
