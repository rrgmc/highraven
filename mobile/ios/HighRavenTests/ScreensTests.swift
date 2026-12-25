import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized) struct ScreensTests {
        /// In a window of its own, which need not be that of the simulator's screen.
        private func show(_ view: some View, width: Double, _ look: (UIWindow) async throws -> Void) async throws {
            let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
            let window = UIWindow(windowScene: scene)
            window.frame = CGRect(x: 0, y: 0, width: width, height: 700)
            let host = UIHostingController(rootView: view)
            host.traitOverrides.horizontalSizeClass = width < 600 ? .compact : .regular
            window.rootViewController = host
            window.isHidden = false
            window.layoutIfNeeded()
            try await Task.sleep(for: .milliseconds(50))
            try await look(window)
            window.isHidden = true
        }

        /// Has more than one colour.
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
            try await show(sample.view, width: width) { #expect(isDrawn($0)) }
        }

        /// Of turning an iPad, or giving it half of the screen.
        @Test(arguments: [false, true])
        func theOtherLayoutShowsTheSameView(_ hasDetailsBeside: Bool) async throws {
            let parts = Sample.now.parts(SampleBoard.busy)
            parts.setDetailsBeside(hasDetailsBeside)
            parts.look.view = "by-project"
            let target = SessionTarget("claude:search", of: SampleBoard.home.fingerprint)
            parts.open(target)
            for width in [1024.0, 380, 1024] {
                try await show(Shell(parts: parts), width: width) { _ in }
                #expect(parts.look.view == "by-project")
                #expect(parts.desk.open?.target == target)
            }
        }
    }
}
