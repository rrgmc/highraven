import Board
import Darwin
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    /// What a row has with each choice of a session layout, as VoiceOver says it, and how high it is.
    @MainActor
    @Suite(.serialized) struct SessionRowTests {
        private let moment = Moment(now: SampleBoard.now, zone: .gmt)
        /// The busy sample is alike in none of these.
        private let differing: Set<GroupLevel> = [.project, .account, .agent, .machine]

        private func session(_ id: String) throws -> Session { try #require(SampleBoard.busy.data.session(id)) }

        private func hidingAll(_ look: inout SessionLook) {
            (look.state, look.status) = (.hidden, .hidden)
            (look.project, look.account, look.agent, look.machine) = (.hidden, .hidden, .hidden, .hidden)
            (look.progress, look.summary, look.repositories) = (.hidden, false, .hidden)
            (look.pulls, look.checks, look.context, look.lastActivity) = (.hidden, .hidden, .hidden, false)
        }

        private func row(_ session: Session, _ list: ListLook, ground: RowGround? = nil) -> some View {
            SessionButton(session: session, ground: ground) {
                SessionRow(session: session, list: list, moment: moment)
            }
            .frame(width: 380)
        }

        private func listLook(_ change: (inout SessionLook) -> Void) -> ListLook {
            var look = SessionLook()
            change(&look)
            return ListLook(look, differing: differing)
        }

        private func said(_ id: String, _ change: (inout SessionLook) -> Void) async throws -> String {
            try await said(try session(id), listLook(change))
        }

        private func said(_ session: Session, _ list: ListLook) async throws -> String {
            try await Spoken.text(of: row(session, list))
        }

        private func height(_ session: Session, _ change: (inout SessionLook) -> Void) throws -> Double {
            try #require(ImageRenderer(content: row(session, listLook(change))).uiImage).size.height
        }

        @Test func theStateAndTheStatusAreAWordASymbolOrNothing() async throws {
            let keys = try session("claude:keys")
            for look: SessionLook.Mark in [.label, .symbol] {
                let text = try await said("claude:keys") { ($0.state, $0.status) = (look, look) }
                #expect(text.contains("PR blocked"), "\(text)")
            }
            // Then it is the state that shows.
            let stateOnly = try await said("claude:keys") { $0.status = .hidden }
            #expect(stateOnly.contains("Idle") && !stateOnly.contains("PR blocked"), "\(stateOnly)")
            let none = try await said("claude:keys") { ($0.state, $0.status) = (.hidden, .hidden) }
            #expect(!none.contains("Idle") && !none.contains("PR blocked"), "\(none)")
            #expect(none.contains(keys.title))
            // One that says the same as the state goes only with both.
            #expect(try await said("claude:tests") { $0.state = .hidden }.contains("Working"))
            #expect(try await said("claude:tests") { $0.status = .hidden }.contains("Working"))
            #expect(!(try await said("claude:search") { $0.status = .hidden }.contains("Beside that")))
        }

        @Test func aPillIsThereAlwaysWhenItDiffersAsAnIconOrNever() async throws {
            for look: SessionLook.Field in [.always, .whenDifferent, .icon] {
                let text = try await said("codex:docs") { ($0.project, $0.agent, $0.machine) = (look, look, look) }
                for pill in ["Project: example/docs", "Agent: Codex", "Machine: desk"] {
                    #expect(text.contains(pill), "\(look): \(text)")
                }
            }
            let docs = try session("codex:docs")
            let alike = ListLook(listLook { ($0.project, $0.agent) = (.whenDifferent, .hidden) }.look)
            let text = try await said(docs, alike)
            #expect(!text.contains("Project:") && !text.contains("Agent:"), "\(text)")
            #expect(text.contains("Machine: desk"))
            // The groups name it already.
            let grouped = ListLook(alike.look, group: [.machine], differing: differing)
            #expect(!(try await said(docs, grouped).contains("Machine:")))
        }

        @Test func theProgressIsABarACountOrNothing() async throws {
            let bar = try await said("claude:tests") { $0.progress = .bar }
            #expect(bar.contains("Share the database"), "\(bar)")
            let count = try await said("claude:tests") { $0.progress = .count }
            #expect(count.contains("1 of 3 done"), "\(count)")
            func alone(_ progress: SessionLook.Progress) throws -> Double {
                try height(session("claude:tests")) {
                    hidingAll(&$0)
                    ($0.state, $0.progress) = (.label, progress)
                }
            }
            #expect(try alone(.count) < alone(.bar))
            let left = try await said("claude:colours") { $0.progress = .count }
            #expect(left.contains("Tasks: 1 of 2 done"), "\(left)")
            for id in ["claude:tests", "claude:colours", "claude:links"] {
                #expect(!(try await said(id) { $0.progress = .hidden }.contains(" done")))
            }
        }

        @Test func theSummaryTheContextAndTheAgeCanGo() async throws {
            let full = try await said("claude:keys") { _ in }
            for part in ["Seven apps use", "118k", "48 min ago"] { #expect(full.contains(part), "\(full)") }
            let less = try await said("claude:keys") {
                ($0.summary, $0.context, $0.lastActivity) = (false, .hidden, false)
            }
            for part in ["Seven apps use", "118k", "48 min ago"] { #expect(!less.contains(part), "\(less)") }
            #expect(!(try await said("claude:keys") { $0.context = .from80 }.contains("118k")))
            #expect(try await said("claude:login") { $0.context = .from80 }.contains("171k"))
        }

        @Test func eachBranchHasALineUpToANumber() async throws {
            let five = try await said("claude:keys") { ($0.repositories, $0.mostRepositories) = (.atMost, 5) }
            // Those with a problem come first, and say which.
            for part in ["#21 conflict", "#12 changes requested", "2 failed", "and 2 more"] {
                #expect(five.contains(part), "\(five)")
            }
            #expect(!five.contains("with a problem"))
            let two = try await said("claude:keys") { ($0.repositories, $0.mostRepositories) = (.atMost, 2) }
            #expect(two.contains("and 5 more, 2 with a problem"), "\(two)")
            let one = try await said("claude:keys") { _ in }
            #expect(one.contains("#21 open") && !one.contains("conflict") && !one.contains("#64"), "\(one)")
            let keys = try session("claude:keys")
            #expect(
                try height(keys) { ($0.repositories, $0.mostRepositories) = (.atMost, 5) }
                    > height(keys) { ($0.repositories, $0.mostRepositories) = (.atMost, 2) } + 40)
        }

        @Test func pullRequestsAndChecksCanBeOnlyWhatNeedsALook() async throws {
            let problem = try await said("claude:search") { $0.pulls = .problems }
            #expect(problem.contains("#42 changes requested") && !problem.contains("#40"), "\(problem)")
            #expect(!(try await said("claude:invoice") { $0.pulls = .problems }.contains("#38")))
            #expect(try await said("claude:invoice") { _ in }.contains("9 passed"))
            #expect(!(try await said("claude:invoice") { $0.checks = .unlessPassed }.contains("9 passed")))
            #expect(try await said("claude:style") { $0.checks = .unlessPassed }.contains("2 running"))
            let unchecked = try await said("claude:style") { $0.checks = .hidden }
            #expect(unchecked.contains("#7 open") && !unchecked.contains("running"), "\(unchecked)")
            let places = try await said("claude:style") { $0.pulls = .hidden }
            #expect(places.contains("same-words") && !places.contains("#7"), "\(places)")
        }

        @Test func aRowHasOneOfThreeSpacings() throws {
            let heights = try [SessionLook.Spacing.tight, .medium, .wide].map { spacing in
                try height(session("claude:map")) { $0.spacing = spacing }
            }
            #expect(heights[1] == heights[0] + 8 && heights[2] == heights[1] + 8)
        }

        /// The first line goes when nothing is left of it, and what is left of it stays.
        @Test func theFirstLineGoesWhenItIsEmpty() throws {
            var plain = Session(id: "claude:1")
            (plain.title, plain.machine, plain.state) = ("One", "laptop", .idle)
            plain.lastEventAt = SampleBoard.now
            let full = try height(plain) { _ in }
            let withAge = try height(plain) { ($0.state, $0.status, $0.machine) = (.hidden, .hidden, .hidden) }
            let bare = try height(plain, hidingAll)
            #expect(bare < withAge && withAge <= full)
            // The pill has the first line for itself where an age is there, and else its own below the title.
            let withPill = try height(plain) { ($0.state, $0.status) = (.hidden, .hidden) }
            #expect(withPill <= full)
            let pillAlone = try height(plain) {
                hidingAll(&$0)
                $0.machine = .always
            }
            #expect(pillAlone > bare)
        }

        @Test func aRowThatHidesAllStillSaysWhatNeedsALook() async throws {
            let asking = try await said("claude:search", hidingAll)
            #expect(asking.contains("Should the search also look"), "\(asking)")
            #expect(asking.contains("Add a search field") && !asking.contains("#42"), "\(asking)")
            #expect(try await said("claude:export", hidingAll).contains("5-hour limit, resets at 13:30"))
            #expect(try await said("claude:map", hidingAll).localizedCaseInsensitiveContains("possibly stuck"))
        }

        /// Also with its status hidden, when it is the state that shows.
        @Test func oneThatIsSetAsideSaysSo() async throws {
            var aside = try session("claude:search")
            (aside.status, aside.statusAfterWork) = (SessionStatus(.setAside), nil)
            #expect(try await said(aside, ListLook()).contains("Set aside"))
            let hidden = try await said(aside, listLook { $0.status = .hidden })
            #expect(hidden.contains("Needs input") && hidden.contains("Should the search also look"), "\(hidden)")
            // It has no edge.
            #expect(try colours(row(aside, listLook(hidingAll)), [1]) == [[255, 255, 255]])
        }

        /// Of the first points from the left, in the middle of the row.
        private func colours(_ content: some View, _ points: [Int]) throws -> [[UInt8]] {
            let image = try #require(ImageRenderer(content: content.background(.white)).cgImage)
            var pixels = [UInt8](repeating: 0, count: image.width * image.height * 4)
            let context = try #require(
                CGContext(
                    data: &pixels, width: image.width, height: image.height, bitsPerComponent: 8,
                    bytesPerRow: image.width * 4, space: CGColorSpaceCreateDeviceRGB(),
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
            return points.map { x in
                let at = (image.height / 2 * image.width + x) * 4
                return Array(pixels[at..<at + 3])
            }
        }

        @Test func theEdgeStaysAndTheGroundIsBehindTheRow() throws {
            let asking = try session("claude:search")
            let bare = listLook(hidingAll)
            let white: [UInt8] = [255, 255, 255]
            let plain = try colours(row(asking, bare), [1, 10])
            #expect(plain[0] != white && plain[1] == white)
            let striped = try colours(row(asking, bare, ground: .stripe), [1, 10])
            let latest = try colours(row(asking, bare, ground: .latest), [1, 10])
            #expect(striped[1] != white && latest[1] != white && striped[1] != latest[1])
        }
    }
}

/// What VoiceOver reads of a view.
@MainActor
private enum Spoken {
    /// Nothing asks SwiftUI for it otherwise, as VoiceOver is off.
    private static let isOn: Bool = {
        typealias Switch = @convention(c) (Int32) -> Void
        guard let library = dlopen("/usr/lib/libAccessibility.dylib", RTLD_NOW),
            let symbol = dlsym(library, "_AXSSetAutomationEnabled")
        else { return false }
        unsafeBitCast(symbol, to: Switch.self)(1)
        return true
    }()

    static func text(of view: some View) async throws -> String {
        #expect(isOn)
        let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
        let window = UIWindow(windowScene: scene)
        window.frame = CGRect(x: 0, y: 0, width: 400, height: 700)
        window.rootViewController = UIHostingController(rootView: view)
        window.isHidden = false
        defer { window.isHidden = true }
        window.layoutIfNeeded()
        for _ in 0..<100 {
            let labels = labels(window)
            if !labels.isEmpty { return labels.joined(separator: ", ") }
            try await Task.sleep(for: .milliseconds(20))
        }
        return ""
    }

    private static func labels(_ element: NSObject) -> [String] {
        if element.isAccessibilityElement { return [element.accessibilityLabel, element.accessibilityValue].compactMap(\.self) }
        let children = element.accessibilityElements?.compactMap { $0 as? NSObject } ?? []
        return (children.isEmpty ? (element as? UIView)?.subviews ?? [] : children).flatMap(labels)
    }
}
