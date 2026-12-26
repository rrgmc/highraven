import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized) struct ScreensTests {
        /// Has more than one color.
        private func isDrawn(_ window: UIWindow) -> Bool {
            func picture(_ draw: (CGRect) -> Void) -> Data {
                let box = CGRect(origin: .zero, size: window.bounds.size)
                return UIGraphicsImageRenderer(bounds: box).pngData { _ in draw(box) }
            }
            return picture { window.drawHierarchy(in: $0, afterScreenUpdates: true) }.count > 2 * picture { _ in }.count
        }

        /// Nothing of them ends the app, in either layout.
        @Test(arguments: Sample.allCases.filter { $0 != .scan && $0 != .live && $0 != .boardLive }, [380.0, 1024])
        func everyScreenShows(_ sample: Sample, _ width: Double) async throws {
            try await inWindow(sample.view, width: width) { window in
                try await Task.sleep(for: .milliseconds(50))
                #expect(isDrawn(window))
            }
        }
    }
}
