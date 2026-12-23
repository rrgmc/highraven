import Foundation
import Meaning
import Testing

@testable import HighRaven

/// What the system reads of the app, which the project puts together from several files.
@Suite struct BundleTests {
    @Test func theIdentifierNeverChanges() {
        // With another one, what is paired would be lost.
        #expect(Bundle.main.bundleIdentifier == "com.rangelreale.highraven")
    }

    @Test func theIPadCanSplitItsScreen() throws {
        // From the file, as an iPhone leaves out the keys of the iPad.
        let file = Bundle.main.bundleURL.appending(path: "Info.plist")
        let info = try #require(NSDictionary(contentsOf: file))
        #expect((info["UISupportedInterfaceOrientations~ipad"] as? [String])?.count == 4)
        #expect(info["UIRequiresFullScreen"] == nil)
    }

    @Test func theVersionIsKnown() throws {
        let version = try #require(Bundle.main.object(forInfoDictionaryKey: "HighRavenVersion") as? String)
        let short = try #require(Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String)
        #expect(version == short || version.hasPrefix("\(short)-"))
    }

    /// Without these the system ends the app instead of asking.
    @Test(arguments: ["NSCameraUsageDescription", "NSLocalNetworkUsageDescription"])
    func thePermissionsAreExplained(_ key: String) throws {
        let text = try #require(Bundle.main.object(forInfoDictionaryKey: key) as? String)
        #expect(text.count > 40)
    }

    @Test func theCodeOfACollectorOpensTheApp() throws {
        let types = try #require(Bundle.main.object(forInfoDictionaryKey: "CFBundleURLTypes") as? [[String: Any]])
        #expect(types.compactMap { $0["CFBundleURLSchemes"] as? [String] } == [["highraven"]])
    }

    @Test @MainActor func theIconsAreThere() async throws {
        #expect(PillIcons.shared.icon("") == nil)
        await PillIcons.shared.read()
        for id in ["lucide:laptop", "brand:claude"] { #expect(PillIcons.shared.icon(id)?.icon.id == id) }
        #expect(PillIcons.shared.icon("lucide:none") == nil)
        for icon in OwnIcon.allCases { #expect(pathSteps(of: icon.rawValue)?.isEmpty == false) }
    }
}
