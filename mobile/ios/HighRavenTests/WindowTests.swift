import SwiftUI
import Testing
import UIKit

/// The suites that show a window run one at a time, not beside each other as others do. `Drawn` counts for
/// the whole process, so a list that another test shows would count too.
@Suite(.serialized) enum WindowTests {}

/// Shows it in a window of its own, which need not be that of the simulator's screen, with the size classes that a
/// phone or a tablet would give it.
@MainActor
func inWindow<Result>(
    _ view: some View, width: Double = 380, height: Double = 700,
    _ look: @MainActor (UIWindow) async throws -> Result
) async throws -> Result {
    let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
    let window = UIWindow(windowScene: scene)
    window.frame = CGRect(x: 0, y: 0, width: width, height: height)
    let host = UIHostingController(rootView: view)
    host.traitOverrides.horizontalSizeClass = width < 600 ? .compact : .regular
    host.traitOverrides.verticalSizeClass = height < 500 ? .compact : .regular
    window.rootViewController = host
    window.isHidden = false
    defer {
        window.isHidden = true
        window.rootViewController = nil
    }
    window.layoutIfNeeded()
    return try await look(window)
}

/// Looks again and again. The limit is long enough for a busy computer: a test that passes never waits for it.
@MainActor
func waitUntil(_ what: Comment, _ isSo: @MainActor () -> Bool) async throws {
    let end = ContinuousClock.now + .seconds(30)
    while !isSo() {
        try #require(ContinuousClock.now < end, what)
        try await Task.sleep(for: .milliseconds(10))
    }
}
