import Darwin
import SwiftUI
import Testing
import UIKit

/// What VoiceOver reads of a view.
@MainActor
enum Spoken {
    /// Nothing asks SwiftUI for it otherwise, as VoiceOver is off.
    private static let isOn: Bool = {
        typealias Switch = @convention(c) (Int32) -> Void
        guard let library = dlopen("/usr/lib/libAccessibility.dylib", RTLD_NOW),
            let symbol = dlsym(library, "_AXSSetAutomationEnabled")
        else { return false }
        unsafeBitCast(symbol, to: Switch.self)(1)
        return true
    }()

    /// The names of the actions that VoiceOver offers in it.
    static func actions(of view: some View) async throws -> [String] {
        try await read(view, width: 400, height: 700) { window in
            elements(window).flatMap { $0.accessibilityCustomActions?.map(\.name) ?? [] }
        }
    }

    /// In a window of this size, with the size classes that a phone or a tablet would give it. Only what is in
    /// sight is there of a list that scrolls.
    static func text(of view: some View, width: Double = 400, height: Double = 700) async throws -> String {
        try await read(view, width: width, height: height) { window in
            elements(window).flatMap { [$0.accessibilityLabel, $0.accessibilityValue].compactMap(\.self) }
        }.joined(separator: ", ")
    }

    private static func read(
        _ view: some View, width: Double, height: Double, _ read: (UIWindow) -> [String]
    ) async throws -> [String] {
        #expect(isOn)
        let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
        let window = UIWindow(windowScene: scene)
        window.frame = CGRect(x: 0, y: 0, width: width, height: height)
        let host = UIHostingController(rootView: view)
        host.traitOverrides.horizontalSizeClass = width < 600 ? .compact : .regular
        host.traitOverrides.verticalSizeClass = height < 500 ? .compact : .regular
        window.rootViewController = host
        window.isHidden = false
        defer { window.isHidden = true }
        window.layoutIfNeeded()
        // A form fills its rows one after the other, so it is read once nothing more comes.
        var (last, same) = ([String](), 0)
        for _ in 0..<250 {
            let text = read(window)
            same = text == last ? same + 1 : 0
            if !text.isEmpty && same == 5 { break }
            last = text
            try await Task.sleep(for: .milliseconds(20))
        }
        return last
    }

    private static func elements(_ element: NSObject) -> [NSObject] {
        if element.isAccessibilityElement { return [element] }
        let children = element.accessibilityElements?.compactMap { $0 as? NSObject } ?? []
        return (children.isEmpty ? (element as? UIView)?.subviews ?? [] : children).flatMap(elements)
    }
}
