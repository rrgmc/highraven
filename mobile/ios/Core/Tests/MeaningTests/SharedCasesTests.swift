import Foundation
import Meaning
import TestSupport
import Testing

/// The test of a file of cases, which runs every case that the file has.
protocol CasesSuite {
    static var file: String { get }
    /// More cases of the same, for the levels and switches that a session can have.
    static var attentionFile: String? { get }
    static func cases() throws -> [SharedCase]
}

extension CasesSuite {
    static var attentionFile: String? { nil }

    static var files: [String] { [file] + (attentionFile.map { [$0] } ?? []) }
}

private let suites: [any CasesSuite.Type] = [
    BranchCases.self, CheckLinkCases.self, CountsCases.self, FailureCases.self, FeedCases.self, HoursCases.self,
    HoursSettingsCases.self,
    LayoutCases.self, LinkCases.self, LookCases.self, NoticeCases.self, OldProjectsCases.self,
    OldSettingsCases.self, PairingCases.self,
    PairingLinkCases.self, PillCases.self, PullsSummaryCases.self, RenameCases.self, RowsCases.self,
    ProgressCases.self, SchedulesCases.self, SearchCases.self, SessionCases.self, StatusCases.self, SubagentCases.self, TaskCases.self,
    TextCases.self,
    TimelineCases.self, TimesCases.self, UnseenCases.self, UsageCases.self, ViewCases.self,
]

extension SharedCase {
    /// Fails with the name of the case and with what differs.
    func expect(_ actual: JSON, sourceLocation: SourceLocation = #_sourceLocation) {
        if let difference = difference(to: actual) {
            Issue.record(Comment(rawValue: difference), sourceLocation: sourceLocation)
        }
    }
}

@Suite struct SharedCasesTests {
    /// None is left out on a phone.
    @Test func everyFileHasItsTest() throws {
        let files = SharedCases.files().map { String($0.path.dropFirst(SharedCases.folder.path.count + 1)) }
        #expect(files.sorted() == suites.flatMap { $0.files }.sorted())
        for suite in suites { #expect(try !suite.cases().isEmpty) }
    }

    /// The reader of this package reads the files as the system's does.
    @Test(arguments: SharedCases.files())
    func theFileIsReadAsTheSystemReadsIt(_ file: URL) throws {
        func json(_ value: Any) throws -> JSON {
            switch value {
            case is NSNull: .null
            case let value as NSNumber where CFGetTypeID(value) == CFBooleanGetTypeID(): .bool(value.boolValue)
            case let value as NSNumber:
                CFNumberIsFloatType(value) ? .number(value.doubleValue) : .integer(value.intValue)
            case let value as String: .text(value)
            case let value as [Any]: .list(try value.map(json))
            default: .object(try #require(value as? [String: Any]).mapValues(json))
            }
        }
        let data = try Data(contentsOf: file)
        #expect(try jsonObject(of: data).map(JSON.object) == json(JSONSerialization.jsonObject(with: data)))
    }
}
