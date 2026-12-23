import TestSupport
import Testing

@Test func boardHasNoScreens() throws {
    #expect(try modulesImported(by: "Board").isDisjoint(with: ["UIKit", "SwiftUI", "WidgetKit"]))
}
