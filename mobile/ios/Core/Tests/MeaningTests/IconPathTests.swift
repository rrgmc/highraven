import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct IconPathTests {
    private func points(_ steps: [PathStep]) -> [PathPoint] {
        steps.flatMap { step -> [PathPoint] in
            switch step {
            case .move(let to), .line(let to): [to]
            case .curve(let first, let second, let to): [first, second, to]
            case .close: []
            }
        }
    }

    private func ends(of steps: [PathStep]) -> [PathPoint] { steps.compactMap { points([$0]).last } }

    private func isClose(_ a: PathPoint, _ b: PathPoint) -> Bool { abs(a.x - b.x) < 1e-9 && abs(a.y - b.y) < 1e-9 }

    @Test func everyIconCanBeDrawn() throws {
        let library = IconLibrary(
            tsv: try Data(contentsOf: Repository.folder.appending(path: "resources/icons/icons.tsv")))
        #expect(library.all.count > 5000)
        let box = -0.5...24.5
        for icon in library.all {
            for shape in [icon.lines, icon.fill] where !shape.isEmpty {
                let steps = try #require(pathSteps(of: shape), "\(icon.id)")
                #expect(steps.count > 1, "\(icon.id)")
                // One number that was read wrongly soon leads out of the box of 24 by 24. What a curve bends
                // towards may lie outside.
                #expect(ends(of: steps).allSatisfy { box.contains($0.x) && box.contains($0.y) }, "\(icon.id)")
            }
        }
    }

    @Test func readsEachCommand() {
        #expect(
            pathSteps(of: "M1 2L3 4H5V6C1 1 2 2 3 3Z")
                == [
                    .move(PathPoint(1, 2)), .line(PathPoint(3, 4)), .line(PathPoint(5, 4)), .line(PathPoint(5, 6)),
                    .curve(PathPoint(1, 1), PathPoint(2, 2), to: PathPoint(3, 3)), .close,
                ])
        #expect(pathSteps(of: "") == [])
    }

    @Test(arguments: [
        ("M1 2l2 2h2v2c-4 -5 -3 -4 -2 -3", "M1 2L3 4H5V6C1 1 2 2 3 3"),
        // More places after a move are lines.
        ("M1 1 2 2 3 1", "M1 1L2 2L3 1"),
        ("m1 1 1 1 1 -1", "M1 1L2 2L3 1"),
        ("M0 0L1 1 2 2h1 1", "M0 0L1 1L2 2H3H4"),
        // A smooth curve mirrors the one before it, and only one of its own kind.
        ("M0 0C0 1 1 2 2 2S4 3 4 4", "M0 0C0 1 1 2 2 2C3 2 4 3 4 4"),
        ("M0 0c0 1 1 2 2 2s2 1 2 2", "M0 0C0 1 1 2 2 2C3 2 4 3 4 4"),
        ("M1 1S2 2 3 1", "M1 1C1 1 2 2 3 1"),
        ("M0 0Q1 1 2 0T4 0", "M0 0Q1 1 2 0Q3 -1 4 0"),
        ("M0 0q1 1 2 0t2 0", "M0 0Q1 1 2 0Q3 -1 4 0"),
        ("M0 0C0 1 1 2 2 2T4 4", "M0 0C0 1 1 2 2 2Q2 2 4 4"),
        ("M0 0Q3 3 6 0", "M0 0C2 2 4 2 6 0"),
        // After a part that is closed, the pen is back at its beginning.
        ("M1 1h2v2zl1 1", "M1 1H3V3ZM1 1L2 2"),
        ("M1 1h2v2zm1 1h1", "M1 1H3V3ZM2 2H3"),
        // Numbers need nothing between them where it is clear.
        ("M.5.5-1-2", "M0.5 0.5L-1 -2"),
        ("M1e1-1.5E-1,+2,3", "M10 -0.15L2 3"),
        ("M0 0a1 1 0 01.5.5", "M0 0A1 1 0 0 1 0.5 0.5"),
        ("M0 0a1 1 0 112 0", "M0 0A1 1 0 1 1 2 0"),
        (" M 1 , 2 \n L 3\t4 ", "M1 2L3 4"),
        // An arc without a radius is a line, and one that leads nowhere is nothing.
        ("M0 0A0 1 0 0 1 2 2", "M0 0L2 2"),
        ("M1 1A5 5 0 0 1 1 1L2 2", "M1 1L2 2"),
        // Turned by a quarter, the two radii change places. One that is too small grows.
        ("M0 0A2 4 90 0 1 3 3", "M0 0A4 2 0 0 1 3 3"),
        ("M0 0A1 1 0 0 1 10 0", "M0 0A5 5 0 0 1 10 0"),
        ("M0 0A-5 5 0 0 1 10 0", "M0 0A5 5 0 0 1 10 0"),
    ])
    func means(_ data: String, _ same: String) throws {
        let a = try #require(pathSteps(of: data))
        let b = try #require(pathSteps(of: same))
        #expect(a.count == b.count)
        #expect(zip(points(a), points(b)).allSatisfy(isClose), "\(a)")
    }

    @Test(arguments: [
        "L1 1", "M1", "M1 1 2", "M1 1X2 2", "M1 1A1 1 0 2 1 3 3", "M1 1L..5 1", "1 1", "M1 1z3", "M1 1L-",
    ])
    func whatIsNoPathIsNone(_ data: String) { #expect(pathSteps(of: data) == nil) }

    /// Of the four arcs between two places, the two flags say which: around which middle, and how far.
    @Test(arguments: [
        ("0 0", PathPoint(10, 0), 1), ("0 1", PathPoint(0, 10), 1), ("1 0", PathPoint(0, 10), 3),
        ("1 1", PathPoint(10, 0), 3),
    ])
    func anArcGoesTheRightWay(_ flags: String, _ middle: PathPoint, _ quarters: Int) throws {
        let steps = try #require(pathSteps(of: "M0 0A10 10 0 \(flags) 10 10")).dropFirst()
        #expect(steps.count == quarters)
        #expect(steps.last.map { points([$0]).last } == PathPoint(10, 10))
        var pen = PathPoint(0, 0)
        for step in steps {
            guard case .curve(let first, let second, let to) = step else {
                Issue.record("\(step) is no curve")
                return
            }
            for t in stride(from: 0, through: 1, by: 0.125) {
                let parts = [pow(1 - t, 3), 3 * pow(1 - t, 2) * t, 3 * (1 - t) * t * t, t * t * t]
                let way = zip(parts, [pen, first, second, to])
                let x = way.reduce(0) { $0 + $1.0 * $1.1.x }
                let y = way.reduce(0) { $0 + $1.0 * $1.1.y }
                #expect(abs(hypot(x - middle.x, y - middle.y) - 10) < 0.01)
            }
            pen = to
        }
    }

    @Test func aLogoKeepsItsColourWhereItShows() throws {
        let library = IconLibrary(
            tsv: try Data(contentsOf: Repository.folder.appending(path: "resources/icons/icons.tsv")))
        let (ink, white, black) = (RGB(0x123456), RGB(0xFFFFFF), RGB(0))
        #expect(try #require(library.icon("brand:claude")).colour(ink: ink, ground: white) == RGB(0xD97757))
        #expect(try #require(library.icon("brand:openai")).colour(ink: ink, ground: black) == ink, "black on black")
        #expect(try #require(library.icon("lucide:laptop")).colour(ink: ink, ground: white) == ink, "a line icon")
    }

    @Test func readsColours() {
        #expect(RGB(text: "#ff8000") == RGB(red: 1, green: 128 / 255, blue: 0))
        for wrong in ["", "ff8000", "#ff80", "#ff80zz", "#-f8000"] { #expect(RGB(text: wrong) == nil) }
        #expect(abs(RGB(0).contrast(with: RGB(0xFFFFFF)) - 21) < 1e-9)
        #expect(RGB(0).mixed(with: RGB(0xFFFFFF), by: 0.25) == RGB(red: 0.25, green: 0.25, blue: 0.25))
    }
}
