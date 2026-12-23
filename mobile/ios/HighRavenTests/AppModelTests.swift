import Board
import Foundation
import Testing

@testable import HighRaven

@MainActor
struct AppModelTests {
    private let link =
        "highraven:pair?v=1&host=192.0.2.10&port=47611&name=Home&key=" + String(repeating: "0123456789abcdef", count: 4)

    @Test func aLinkOffersItsCollectorAlsoWhileAnotherSheetIsOpen() throws {
        let model = AppModel()
        model.sheet = .collectors
        model.open(try #require(URL(string: link)))
        // SwiftUI says that the collectors have closed once pairing takes their place.
        model.sheetClosed()
        #expect(model.sheet == .pair)
        #expect(model.offered?.name == "Home")

        model.sheet = nil
        model.sheetClosed()
        #expect(model.offered == nil)
    }
}
