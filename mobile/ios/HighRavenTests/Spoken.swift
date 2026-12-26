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
        try await read(view, width: width, height: height) { [text(in: $0)].filter { !$0.isEmpty } }
            .joined(separator: ", ")
    }

    /// The same of a window that shows already, as it is now.
    static func text(in window: UIWindow) -> String {
        #expect(isOn)
        return elements(window).flatMap { [$0.accessibilityLabel, $0.accessibilityValue].compactMap(\.self) }
            .joined(separator: ", ")
    }

    /// The first one there whose label has this in it. Nil when there is none.
    static func element(_ text: String, in window: UIWindow) -> NSObject? {
        #expect(isOn)
        return elements(window).first { $0.accessibilityLabel?.contains(text) == true }
    }

    private static func read(
        _ view: some View, width: Double, height: Double, _ read: (UIWindow) -> [String]
    ) async throws -> [String] {
        #expect(isOn)
        return try await inWindow(view, width: width, height: height) { window in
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
    }

    private static func elements(_ element: NSObject) -> [NSObject] {
        if element.isAccessibilityElement { return [element] }
        let children = element.accessibilityElements?.compactMap { $0 as? NSObject } ?? []
        return (children.isEmpty ? (element as? UIView)?.subviews ?? [] : children).flatMap(elements)
    }
}
