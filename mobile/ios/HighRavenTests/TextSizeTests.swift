import Board
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

@MainActor
@Suite struct TextSizeTests {
    @Test func theSystemsSizeIsNamed() {
        #expect(UIContentSizeCategory.large.systemWords == "Same as the system (100%)")
        #expect(UIContentSizeCategory.extraExtraExtraLarge.systemWords == "Same as the system (135%)")
        #expect(UIContentSizeCategory.accessibilityExtraExtraExtraLarge.systemWords == "Same as the system (310%)")
        #expect(UIContentSizeCategory.unspecified.systemWords == "Same as the system")
    }

    @Test func aLargerSizeIsLarger() {
        let sizes = TextSize.allCases.map(\.category)
        #expect(zip(sizes, sizes.dropFirst()).allSatisfy { $0 < $1 })
    }
}

extension WindowTests {
    @MainActor
    @Suite struct TextSizeInWindow {
        @Observable
        final class Choice {
            var size: TextSize?
            @ObservationIgnored var onPage: DynamicTypeSize?
            @ObservationIgnored var inSheet: DynamicTypeSize?
        }

        private struct Told: View {
            let tell: (DynamicTypeSize) -> Void
            @Environment(\.dynamicTypeSize) private var size

            var body: some View { Text("One").onChange(of: size, initial: true) { tell(size) } }
        }

        private struct Page: View {
            let choice: Choice

            var body: some View {
                Told { choice.onPage = $0 }
                    .sheet(isPresented: .constant(true)) { Told { choice.inSheet = $0 } }
                    .textSize(choice.size)
            }
        }

        /// The sheet is not in the view that sets the size.
        @Test func theSheetsHaveItToo() async throws {
            let system = try #require(DynamicTypeSize(UIApplication.shared.preferredContentSizeCategory))
            let choice = Choice()
            try await inWindow(Page(choice: choice)) { _ in
                try await waitUntil("the system's") { choice.onPage == system && choice.inSheet == system }
                choice.size = .percent80
                try await waitUntil("its own") { choice.onPage == .xSmall && choice.inSheet == .xSmall }
                #expect(DynamicTypeSize(UIApplication.shared.preferredContentSizeCategory) == system)
                choice.size = .percent160
                try await waitUntil("another") { choice.onPage == .accessibility1 && choice.inSheet == .accessibility1 }
                choice.size = nil
                try await waitUntil("the system's again") { choice.onPage == system && choice.inSheet == system }
            }
        }
    }
}
