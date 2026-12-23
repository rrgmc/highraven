import Foundation
import Meaning
import Observation

/// What came of a check that was asked for. Android's `Answer`, which here is that of a collector.
public enum UpdateAnswer: Hashable, Sendable {
    case none, asking, latest, failed
}

public struct UpdateState: Hashable, Sendable {
    /// The version that runs.
    public var current: String
    /// The automatic checks.
    public var isOn = true
    /// The newest one that is known, when it is newer.
    public var release: Release?
    /// Whether `release` was not told yet.
    public var isNews = false
    public var answer = UpdateAnswer.none

    public init(
        current: String, isOn: Bool = true, release: Release? = nil, isNews: Bool = false,
        answer: UpdateAnswer = .none
    ) {
        self.current = current
        self.isOn = isOn
        self.release = release
        self.isNews = isNews
        self.answer = answer
    }
}

/// Whether a newer version of the app is out (docs/mobile.md, "Updates"). It only tells: the user signs and
/// installs it. What it knows is in one file, also the last manifest, as the system ends the app at any time.
@MainActor
@Observable
public final class Updates {
    /// What version.sh gives a build without a version.
    public static let unversioned = "0.0.0"

    public private(set) var state: UpdateState

    @ObservationIgnored private let file: URL
    @ObservationIgnored private let now: @MainActor () -> Instant
    /// The text of the latest release's update.json. Nil when it could not be had.
    @ObservationIgnored private let fetch: @MainActor () async -> String?
    @ObservationIgnored private var stored: JSONObject = [:]
    @ObservationIgnored private var isAsking = false

    public convenience init(file: URL, current: String) {
        let source = ManifestSource(version: current)
        self.init(file: file, current: current) { await source.fetch() }
    }

    public init(
        file: URL, current: String, now: @escaping @MainActor () -> Instant = { .now },
        fetch: @escaping @MainActor () async -> String?
    ) {
        self.file = file
        self.now = now
        self.fetch = fetch
        state = UpdateState(current: current)
        if case .text(let text) = StoredText(file) { stored = jsonObject(of: text) ?? [:] }
        tell()
    }

    /// Each time that the app comes to the front: asks when it is on and a day has passed.
    public func appOpened() async {
        // One that was built by hand has no version to compare.
        guard state.isOn, state.current != Self.unversioned, isCheckDue(last: stored.time(Key.lastCheck), now: now())
        else { return }
        await ask()
    }

    /// Asks now, and says what came of it.
    public func checkNow() async {
        state.answer = .asking
        await ask()
    }

    public func setOn(_ isOn: Bool) { keep(Key.enabled, .bool(isOn)) }

    /// The user has seen the notice, whatever they chose. It does not come again for this version.
    public func dismiss() {
        if let version = state.release?.version { keep(Key.dismissed, .text(version)) }
    }

    private func ask() async {
        // The one that is under way answers for both.
        if isAsking { return }
        isAsking = true
        defer { isAsking = false }
        // Before it, so that a device without a network does not ask each time that the app is opened.
        keep(Key.lastCheck, .text(now().text))
        let text = await fetch()
        let isRead = text.flatMap(Manifest.init) != nil
        if isRead, let text { keep(Key.manifest, .text(text)) }
        if state.answer == .asking { state.answer = !isRead ? .failed : state.release == nil ? .latest : .none }
    }

    private func keep(_ key: String, _ value: JSON) {
        stored[key] = value
        tell()
        // On a full disk it lasts until the app ends, and then costs one more check or notice.
        try? writeWhole(file, stored.jsonText)
    }

    private func tell() {
        var next = state
        next.isOn = stored.flagOrNil(Key.enabled) ?? true
        next.release = Manifest(stored.text(Key.manifest))?.newer(than: state.current)
        next.isNews = next.release.map { $0.version != stored.text(Key.dismissed) } ?? false
        if next != state { state = next }
    }

    private enum Key {
        static let enabled = "enabled"
        static let lastCheck = "last_check"
        static let dismissed = "dismissed_version"
        static let manifest = "manifest"
    }
}
