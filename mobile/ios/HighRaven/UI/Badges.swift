import Meaning
import SwiftUI

struct Badge: View {
    enum Form {
        /// What is so.
        case filled
        /// What waits for me, to find at a glance: white on `Color.urgent`, whatever the tone.
        case solid
        /// Of a pull request, such as its review.
        case outlined
        /// A guess.
        case broken
    }

    let text: String
    let tone: Tone
    var form = Form.filled
    /// When the text alone does not say it.
    var spoken: String?
    /// Before the text: a padlock.
    var isLocked: Bool

    init(_ text: String, _ tone: Tone, form: Form = .filled, spoken: String? = nil, isLocked: Bool = false) {
        self.text = text
        self.tone = tone
        self.form = form
        self.spoken = spoken
        self.isLocked = isLocked
    }

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 6)
        HStack(spacing: 4) {
            if isLocked { Image(systemName: DotShape.lockSymbol).imageScale(.small).accessibilityHidden(true) }
            Text(text).lineLimit(1)
        }
        .font(.caption.weight(form == .solid ? .semibold : .medium))
        .foregroundStyle(ink)
        .padding(.horizontal, 7)
        .padding(.vertical, 2)
        .background {
            switch form {
            case .filled: shape.fill(tone.fill)
            case .solid: shape.fill(Color.urgent)
            case .outlined: shape.strokeBorder(tone.mark)
            case .broken: shape.strokeBorder(tone.mark, style: StrokeStyle(lineWidth: 1, dash: [4, 3]))
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(spoken ?? text)
    }

    private var ink: Color {
        switch form {
        case .filled: tone.ink
        case .solid: .white
        // On the screen's own color the words need no more than the usual ink.
        case .outlined, .broken: .primary
        }
    }
}

/// What a session's status is, as a label or a symbol, as `look` has it. One that is set aside is a square,
/// and an approval a padlock.
struct StatusBadge: View {
    let session: Session
    var look = SessionLook()

    var body: some View {
        let form = session.mayNeedInput && !session.isLeftOut ? Badge.Form.broken : .filled
        switch look.status {
        case .label:
            Badge(
                Texts.badge(session), Tone(session), form: session.surelyNeedsMe ? .solid : form,
                isLocked: DotShape(session) == .lock)
        case .symbol:
            SymbolAlone(
                spoken: Texts.badge(session), tone: Tone(session), shape: DotShape(session), form: form)
        }
    }
}

/// In place of a label, so it is a little larger than a dot beside one, and VoiceOver says the label.
private struct SymbolAlone: View {
    let spoken: String
    let tone: Tone
    let shape: DotShape
    let form: Badge.Form

    var body: some View {
        Dot(
            tone.mark, size: 14, isOutline: form != .filled, shape: shape, isBroken: form == .broken
        )
        .accessibilityElement()
        .accessibilityLabel(spoken)
    }
}

/// Possibly stuck, failing checks, ready to merge, merged, stale and archived.
struct AttentionBadges: View {
    let session: Session

    var body: some View {
        if session.isStuck { Badge("Possibly stuck", session.isLeftOut ? .neutral : .attention) }
        // While the session goes on it may see to it, and the pull request says it.
        let isUnderWay = session.work.map { !$0.isLeft && $0.reason == .checksFailed } ?? false
        if session.forge.hasFailingChecks && !isUnderWay {
            Badge("Checks failing", .bad)
        }
        if session.workBadge == .readyToMerge { Badge("Ready to merge", .good) }
        if session.workBadge == .merged { Badge("Merged", .merged) }
        if session.workBadge == .tagPassed { Badge("\(Texts.shortRef(session.work?.tag ?? "")) passed", .good) }
        if session.workBadge == .pushed { Badge("Pushed to \(Texts.shortRef(session.work?.branch ?? ""))", .merged) }
        if session.isStale { Badge("Stale", .neutral) }
        if session.isArchived { Badge(Texts.hidden, .neutral) }
    }
}

/// "2/4", of a session that stopped before its list was done. With only the count of the progress also that of
/// one at work, or "~60%".
struct CountBadge: View {
    let session: Session
    let look: SessionLook
    let moment: Moment

    private var progress: SessionLook.Progress { look.progress }
    /// Its line then has the same count, in a gray bar or from a report that is older than the list.
    private var isOnItsLine: Bool {
        session.hasRoomForProgress(moment)
            && look.progressLine(of: session, now: moment.now)?.hasCount(of: session.tasks) == true
    }

    var body: some View {
        if progress == .hidden || isOnItsLine {
            EmptyView()
        } else if session.hasUnfinishedTasks(now: moment.now) {
            let (done, all) = (session.tasks.completed, session.tasks.count)
            Badge("\(done)/\(all)", .neutral, spoken: "Tasks: \(done) of \(all) done")
        } else if progress == .count, let shown = session.shownProgress(now: moment.now), let count = shown.count {
            Badge(count, .neutral, spoken: shown.spoken(moment))
        }
    }
}

/// What a mark looks like, as on the desktop: a status is round, one that is set aside is square, and one that
/// waits for an approval is a padlock.
enum DotShape {
    case round, square, lock

    static let lockSymbol = "lock.fill"

    init(_ session: Session) { self = session.isSetAside ? .square : session.needsApproval ? .lock : .round }

    /// Of a value of a filter.
    init(status value: String) {
        self =
            switch value {
            case StatusKind.setAside.rawValue: .square
            case SessionFilter.needsApproval: .lock
            default: .round
            }
    }
}

/// Says nothing by itself: what it stands for is written beside it, or said by `SymbolAlone`.
struct Dot: View {
    let color: Color
    var isOutline: Bool
    var shape: DotShape
    /// Of an outline: that of a guess.
    var isBroken: Bool
    @ScaledMetric(relativeTo: .caption) private var side = 10.0

    init(
        _ color: Color, size: Double = 10, isOutline: Bool = false, shape: DotShape = .round, isBroken: Bool = false
    ) {
        self.color = color
        self.isOutline = isOutline
        self.shape = shape
        self.isBroken = isBroken
        _side = ScaledMetric(wrappedValue: size, relativeTo: .caption)
    }

    var body: some View {
        let outline = RoundedRectangle(cornerRadius: shape == .square ? side / 5 : side / 2)
        Group {
            if shape == .lock {
                // Always filled, as no guess has it.
                Image(systemName: DotShape.lockSymbol).resizable().scaledToFit().foregroundStyle(color)
            } else if isOutline {
                outline.strokeBorder(color, style: StrokeStyle(lineWidth: 2, dash: isBroken ? [3, 2] : []))
            } else {
                outline.fill(color)
            }
        }
        .frame(width: side, height: side)
        .accessibilityHidden(true)
    }
}

/// Parts of a whole, in a thin bar. None when there is nothing to show. The words beside it say the same.
struct PartsBar: View {
    let parts: [(tone: Tone, count: Int)]

    var body: some View {
        let shown = parts.filter { $0.count > 0 }
        let all = shown.reduce(0.0) { $0 + Double($1.count) }
        if all > 0 {
            GeometryReader { place in
                let room = max(0, place.size.width - Double(shown.count - 1))
                HStack(spacing: 1) {
                    ForEach(shown.indices, id: \.self) { at in
                        shown[at].tone.mark.frame(width: room * Double(shown[at].count) / all)
                    }
                }
            }
            .frame(height: 6)
            .clipShape(.capsule)
            .accessibilityHidden(true)
        }
    }
}

/// The checks by how they are. Skipped ones have no part.
struct ChecksBar: View {
    let checks: Checks

    var body: some View {
        PartsBar(parts: [
            (Tone(passedIn: checks), checks.passed), (.bad, checks.failed),
            (.attention, checks.running), (.neutral, checks.queued),
        ])
    }
}

/// How full it is, from 0 to 1.
struct Meter: View {
    let share: Double
    let tone: Tone
    var height = 6.0

    var body: some View {
        GeometryReader { place in
            Capsule().fill(Color(.tertiarySystemFill))
            Capsule().fill(tone.mark).frame(width: place.size.width * min(max(share, 0), 1))
        }
        .frame(height: height)
        .accessibilityHidden(true)
    }
}

extension Meter {
    /// How far a session is: gray for what may not be so any more.
    init(percent: Int, isOld: Bool, look: ProgressBars.Look) {
        self.init(
            share: Double(percent) / 100, tone: isOld ? .neutral : percent == 100 ? .good : .busy, height: look.height)
    }
}

/// A piece for each step of a session: `done` for done, pale blue for the one that goes on, red for failed, and
/// gray for to do, or for all of what may not be so any more. With `shares`, of the jobs of checks, one that goes on
/// is orange, as in their own bar, and filled so many percent.
struct StepsBar: View {
    let steps: [TaskStatus]
    let isOld: Bool
    let done: Tone
    let height: Double
    var shares: [Int] = []

    var body: some View {
        HStack(spacing: 1.5) {
            ForEach(steps.indices, id: \.self) { index in
                if steps[index] == .inProgress, shares.indices.contains(index) {
                    GeometryReader { place in
                        color(.inProgress)
                        busy.frame(width: place.size.width * Double(shares[index]) / 100)
                    }
                } else {
                    color(steps[index])
                }
            }
        }
        .frame(height: height)
        .clipShape(Capsule())
        .accessibilityHidden(true)
    }

    private var busy: Color { (isOld ? Tone.neutral : shares.isEmpty ? .busy : .attention).mark }

    private func color(_ step: TaskStatus) -> Color {
        switch step {
        case .completed: (isOld ? .neutral : done).mark
        case .inProgress: busy.opacity(0.45)
        case .failed: isOld ? Tone.neutral.mark : Tone.bad.mark
        case .pending: Color(.tertiarySystemFill)
        }
    }
}

/// A whole bar, or one with a piece for each step of its list, or the pieces under the whole one when it has a
/// share of its own. The pieces are gray when the list may be out of date.
struct ProgressBars: View {
    /// How high they are, and the color of the steps that are done.
    struct Look {
        let height: Double
        let stepsUnder: Double
        let gap: Double
        let done: Tone

        /// Both fit in a line of text.
        static let row = Look(height: 6, stepsUnder: 3, gap: 2, done: .busy)
        /// There is more room, and the steps have the colors of the checklist under them.
        static let page = Look(height: 10, stepsUnder: 8, gap: 6, done: .good)
        /// Alone over the checklist, in the colors of the lists.
        static let tasks = Look(height: 10, stepsUnder: 8, gap: 6, done: .busy)
    }

    let progress: ShownProgress
    let look: Look

    var body: some View {
        let hasWhole = progress.steps.isEmpty || progress.hasOwnShare
        VStack(spacing: look.gap) {
            if hasWhole, let percent = progress.percent {
                Meter(percent: percent, isOld: progress.isShareOld, look: look)
            }
            if !progress.steps.isEmpty {
                StepsBar(
                    steps: progress.steps, isOld: progress.isOld, done: look.done,
                    height: hasWhole ? look.stepsUnder : look.height, shares: progress.shares)
            }
        }
    }
}

/// How full something is, from 0 to 1, clockwise from the top.
struct Pie: View {
    let share: Double
    let tone: Tone
    @ScaledMetric(relativeTo: .footnote) private var side = 12.0

    var body: some View {
        ZStack {
            Circle().fill(Color(.tertiarySystemFill))
            PieShape(share: min(max(share, 0), 1)).fill(tone.mark)
        }
        .frame(width: side, height: side)
        .accessibilityHidden(true)
    }
}

private struct PieShape: Shape {
    let share: Double

    func path(in rect: CGRect) -> Path {
        if share >= 1 { return Path(ellipseIn: rect) }
        var path = Path()
        let middle = CGPoint(x: rect.midX, y: rect.midY)
        path.move(to: middle)
        path.addArc(
            center: middle, radius: rect.width / 2, startAngle: .degrees(-90), endAngle: .degrees(360 * share - 90),
            clockwise: false)
        path.closeSubpath()
        return path
    }
}

/// My own color, which can be any, so the name stands beside it and not on it.
struct CategoryMark: View {
    let category: SessionCategory

    var body: some View {
        HStack(spacing: 4) {
            Dot(RGB(text: category.color).map(Color.init) ?? Tone.neutral.mark)
            Text(category.name).quiet()
        }
        .accessibilityElement(children: .combine)
        .accessibilityLabel("Category: \(category.name)")
    }
}

extension View {
    /// What goes with something, and is not what one looks for first.
    func quiet(lines: Int? = 1) -> some View {
        font(.footnote).foregroundStyle(.secondary).atMost(lines)
    }

    /// The name of a repository that the session is not busy with. What the forges say of it is not faded.
    func faded(_ isFaded: Bool) -> some View { opacity(isFaded ? 0.6 : 1) }

    /// Cut after so many lines, but not with the largest text sizes, where a line holds a word or two.
    func atMost(_ lines: Int?) -> some View { modifier(LineLimit(lines: lines)) }
}

private struct LineLimit: ViewModifier {
    let lines: Int?
    @Environment(\.dynamicTypeSize) private var size

    func body(content: Content) -> some View { content.lineLimit(size.isAccessibilitySize ? nil : lines) }
}
