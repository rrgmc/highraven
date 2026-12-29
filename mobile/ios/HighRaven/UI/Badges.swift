import Meaning
import SwiftUI

struct Badge: View {
    enum Form {
        /// What is so.
        case filled
        /// What waits beside the status.
        case outlined
        /// A guess.
        case broken
    }

    let text: String
    let tone: Tone
    var form = Form.filled
    /// When the text alone does not say it.
    var spoken: String?

    init(_ text: String, _ tone: Tone, form: Form = .filled, spoken: String? = nil) {
        self.text = text
        self.tone = tone
        self.form = form
        self.spoken = spoken
    }

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 6)
        Text(text)
            .font(.caption.weight(.medium))
            .lineLimit(1)
            // On the screen's own color the words need no more than the usual ink.
            .foregroundStyle(form == .filled ? tone.ink : .primary)
            .padding(.horizontal, 7)
            .padding(.vertical, 2)
            .background {
                switch form {
                case .filled: shape.fill(tone.fill)
                case .outlined: shape.strokeBorder(tone.mark)
                case .broken: shape.strokeBorder(tone.mark, style: StrokeStyle(lineWidth: 1, dash: [4, 3]))
                }
            }
            .accessibilityLabel(spoken ?? text)
    }
}

extension Session {
    /// Whether its badge says more than the state, which is a circle where the status is a square.
    var isStatusItsOwn: Bool { Texts.badge(self) != Texts.state(self) }
}

/// What a session's status is, as a label or a symbol, as `look` has them. A status that says the same as the
/// state is a label where either of them is one.
struct StatusBadge: View {
    let session: Session
    var look = SessionLook()

    var body: some View {
        if session.isStatusItsOwn {
            mark(look.status, Texts.badge(session), Tone(session), isSquare: true)
        } else {
            mark(look.status == .label ? .label : look.state, Texts.badge(session), Tone(session))
        }
    }

    @ViewBuilder
    private func mark(_ mark: SessionLook.Mark, _ word: String, _ tone: Tone, isSquare: Bool = false) -> some View {
        let form = session.mayNeedInput && !session.isLeftOut ? Badge.Form.broken : .filled
        switch mark {
        case .label: Badge(word, tone, form: form)
        case .symbol: SymbolAlone(spoken: word, tone: tone, isSquare: isSquare, form: form)
        }
    }
}

/// What waits beside the status.
struct AfterWorkBadge: View {
    let status: SessionStatus
    var look = SessionLook()

    var body: some View {
        let word = Texts.status(status)
        let spoken = "Beside that: \(word)"
        switch look.status {
        case .label: Badge(word, Tone(status.kind), form: .outlined, spoken: spoken)
        case .symbol: SymbolAlone(spoken: spoken, tone: Tone(status.kind), isSquare: true, form: .outlined)
        }
    }
}

/// In place of a label, so it is a little larger than a dot beside one, and VoiceOver says the label.
private struct SymbolAlone: View {
    let spoken: String
    let tone: Tone
    let isSquare: Bool
    let form: Badge.Form

    var body: some View {
        Dot(
            tone.mark, size: 14, isOutline: form != .filled, isSquare: isSquare, isBroken: form == .broken
        )
        .accessibilityElement()
        .accessibilityLabel(spoken)
    }
}

/// Possibly stuck, failing checks, stale and archived.
struct AttentionBadges: View {
    let session: Session

    var body: some View {
        if session.isStuck { Badge("Possibly stuck", session.isLeftOut ? .neutral : .attention) }
        // The second status says it already, while the session is at work.
        if session.forge.hasFailingChecks && session.statusAfterWork?.reason != .checksFailed {
            Badge("Checks failing", .bad)
        }
        if session.isStale { Badge("Stale", .neutral) }
        if session.isArchived { Badge(Texts.hidden, .neutral) }
    }
}

/// "2/4", of a session that stopped before its list was done. With only the count of the progress also that of
/// one at work, or "~60%".
struct CountBadge: View {
    let session: Session
    let progress: SessionLook.Progress
    let moment: Moment

    var body: some View {
        if progress == .hidden {
            EmptyView()
        } else if session.hasUnfinishedTasks(now: moment.now) {
            let (done, all) = (session.tasks.completed, session.tasks.count)
            Badge("\(done)/\(all)", .neutral, spoken: "Tasks: \(done) of \(all) done")
        } else if progress == .count, let shown = session.shownProgress(now: moment.now), let count = shown.count {
            Badge(count, .neutral, spoken: shown.spoken(moment))
        }
    }
}

/// Says nothing by itself: what it stands for is written beside it, or said by `SymbolAlone`. As on the
/// desktop, a status is square, and a state is round.
struct Dot: View {
    let color: Color
    var isOutline: Bool
    var isSquare: Bool
    /// Of an outline: that of a guess.
    var isBroken: Bool
    @ScaledMetric(relativeTo: .caption) private var side = 10.0

    init(_ color: Color, size: Double = 10, isOutline: Bool = false, isSquare: Bool = false, isBroken: Bool = false) {
        self.color = color
        self.isOutline = isOutline
        self.isSquare = isSquare
        self.isBroken = isBroken
        _side = ScaledMetric(wrappedValue: size, relativeTo: .caption)
    }

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: isSquare ? side / 5 : side / 2)
        Group {
            if isOutline {
                shape.strokeBorder(color, style: StrokeStyle(lineWidth: 2, dash: isBroken ? [3, 2] : []))
            } else {
                shape.fill(color)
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
/// gray for to do, or for all of what may not be so any more.
struct StepsBar: View {
    let steps: [TaskStatus]
    let isOld: Bool
    let done: Tone
    let height: Double

    var body: some View {
        HStack(spacing: 1.5) {
            ForEach(steps.indices, id: \.self) { color(steps[$0]) }
        }
        .frame(height: height)
        .clipShape(Capsule())
        .accessibilityHidden(true)
    }

    private func color(_ step: TaskStatus) -> Color {
        switch step {
        case .completed: (isOld ? .neutral : done).mark
        case .inProgress: (isOld ? Tone.neutral : .busy).mark.opacity(0.45)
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
                    height: hasWhole ? look.stepsUnder : look.height)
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
