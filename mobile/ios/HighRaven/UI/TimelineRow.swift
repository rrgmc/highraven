import Meaning
import SwiftUI

/// A row of a session's timeline: a day with how it was spent, or one of its turns, which opens into its
/// entries.
struct TimelineRow: View {
    let row: Timeline.Row
    let moment: Moment
    /// Opens or closes the turn.
    let fold: () -> Void

    var body: some View {
        switch row {
        case .day(let day): DayRow(day: day, moment: moment)
        case .turn(let turn, let lines, let isOpen):
            TurnRow(turn: turn, lines: lines, isOpen: isOpen, moment: moment, fold: fold)
        case .entry(let entry, let lasted): EntryRow(entry: entry, lasted: lasted, moment: moment).padding(.leading, 24)
        case .idle(let seconds, _):
            Text(Texts.idle(for: seconds)).quiet().padding(.leading, 40).padding(.trailing, 16).padding(.vertical, 4)
        case .look: LookedHere()
        // It is no work.
        case .moment(let entry): EntryRow(entry: entry, lasted: nil, moment: moment, isOutside: true)
        }
    }
}

extension Tone {
    fileprivate init(_ spent: Spent) {
        self =
            switch spent {
            case .working: .busy
            case .waiting: .attention
            case .idle, .away: .neutral
            }
    }
}

extension Spent {
    /// A rest is pale, so that the work beside it stands out.
    fileprivate var color: Color { Tone(self).mark.opacity(self == .idle || self == .away ? 0.4 : 1) }
}

/// Between what is new and what I have seen.
private struct LookedHere: View {
    var body: some View {
        HStack(spacing: 10) {
            VStack { Divider() }
            Text(Texts.lookedHere).font(.footnote).layoutPriority(1)
            VStack { Divider() }
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 6)
    }
}

private struct DayRow: View {
    let day: Timeline.Day
    let moment: Moment

    var body: some View {
        let today = LocalDate(moment.now, in: moment.zone)
        let spells = day.spells(until: moment.now, in: moment.zone)
        VStack(alignment: .leading, spacing: 4) {
            Beside(alignment: .firstTextBaseline) {
                Text(Texts.day(day.date, today: today)).font(.subheadline.weight(.semibold))
                Spacer(minLength: 0)
                // The rest of the day is not loaded yet.
                if !day.isPartial { Text(Texts.turnsOfDay(day.turns, waits: day.waits)).quiet() }
            }
            if let first = spells.first, let last = spells.last {
                Strip(spells: spells)
                HStack {
                    Text(Texts.clock(first.from, in: moment.zone))
                    Spacer()
                    Text(day.goesOn && day.date == today ? "now" : Texts.clock(last.to, in: moment.zone))
                }
                .quiet()
                .monospacedDigit()
                if day.isFirst {
                    Flow(spacing: 14) {
                        legend("Working", .working)
                        legend("Waiting for you", .waiting)
                        legend("Idle", .idle)
                    }
                }
            }
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isHeader)
    }

    private func legend(_ name: String, _ spent: Spent) -> some View {
        HStack(spacing: 6) {
            Dot(spent.color, isSquare: true)
            Text(name).quiet()
        }
    }
}

/// The time that was spent, from left to right. It says nothing by itself: the rows below it do.
private struct Strip: View {
    let spells: [Spell]
    @ScaledMetric(relativeTo: .footnote) private var textHeight = 16.0
    private let bar = 14.0
    /// On both sides of a long rest's duration.
    private let aroundRest = 6.0

    var body: some View {
        Canvas { context, size in
            func text(_ seconds: Int) -> GraphicsContext.ResolvedText {
                context.resolve(
                    Text(Texts.duration(seconds: seconds)).font(.footnote).foregroundStyle(.secondary))
            }
            let parts = strip(of: spells, width: size.width) { seconds in
                text(seconds).measure(in: size).width + 2 * aroundRest
            }
            for part in parts {
                if let rest = part.rest {
                    context.draw(text(rest), at: CGPoint(x: (part.left + part.right) / 2, y: size.height / 2))
                } else {
                    let place = CGRect(
                        x: part.left, y: (size.height - bar) / 2, width: part.right - part.left, height: bar)
                    let shape = Path(roundedRect: place, cornerRadius: min(2, place.width / 2))
                    context.fill(shape, with: .color(part.spent.color))
                }
            }
        }
        .frame(height: max(bar, textHeight))
        .accessibilityHidden(true)
    }
}

private struct TurnRow: View {
    let turn: SessionTurn
    let lines: [TimelineLine]
    let isOpen: Bool
    let moment: Moment
    let fold: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            if turn.canOpen {
                Button(action: fold) { head }
                    .buttonStyle(.plain)
                    .accessibilityValue(isOpen ? "Unfolded" : "Folded")
                    .accessibilityHint(isOpen ? "Hides the times" : "Shows each change with its time")
            } else {
                head.accessibilityElement(children: .combine)
            }
            ForEach(lines, id: \.self) { TurnLine(line: $0) }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
        .contentShape(.rect)
        // Also beside the head. A line with a page of its own takes its taps itself.
        .onTapGesture { if turn.canOpen { fold() } }
    }

    private var head: some View {
        let more = joined(turn.goesOn ? Texts.activityReason(turn.last) : nil, Texts.waited(turn))
        return HStack(alignment: .firstTextBaseline, spacing: 10) {
            Text(Texts.clock(turn.start, in: moment.zone)).quiet().monospacedDigit()
            Dot(
                (turn.goesOn ? Tone(turn.last) : .neutral).mark, isOutline: turn.goesOn && turn.last.isInferred
            ).asLetter()
            VStack(alignment: .leading, spacing: 2) {
                Text(Texts.turn(turn, now: moment.now)).font(.subheadline.weight(.semibold))
                if !more.isEmpty { Text(more).quiet(lines: 3) }
            }
            .multilineTextAlignment(.leading)
            .frame(maxWidth: .infinity, alignment: .leading)
            if turn.canOpen {
                Image(systemName: "chevron.right")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(.secondary)
                    .rotationEffect(.degrees(isOpen ? 90 : 0))
                    .accessibilityHidden(true)
            }
        }
        .frame(minHeight: 28)
        .contentShape(.rect)
    }
}

/// What happened in a turn. A pull request opens in the browser when its address is a plain one.
private struct TurnLine: View {
    let line: TimelineLine
    @Environment(\.parts) private var parts
    /// The marks grow with the text.
    @ScaledMetric(relativeTo: .caption) private var markWidth = 16.0

    var body: some View {
        if line.kind == .pull && mayOpen(.pullRequest, line.link) {
            Button {
                parts?.links.open(.pullRequest, line.link)
            } label: {
                HStack(spacing: 8) {
                    content
                    Image(systemName: "arrow.up.right.square").foregroundStyle(.secondary).accessibilityHidden(true)
                }
                .frame(minHeight: 44)
                .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(.isLink)
            .accessibilityHint("Opens in the browser")
        } else {
            content
        }
    }

    private var content: some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            mark.frame(width: markWidth).alignmentGuide(.firstTextBaseline) { $0[.bottom] - 2 }
            Text(line.text)
                .quiet(lines: 3)
                .multilineTextAlignment(.leading)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(.leading, 24)
        .accessibilityElement(children: .combine)
    }

    @ViewBuilder
    private var mark: some View {
        switch line.kind {
        case .summary: icon(.summary)
        case .failure: icon(.failure, Tone.bad.mark)
        case .steps: symbol("checkmark", Tone.good.mark)
        case .pull: icon(.branch)
        case .tag: symbol("tag", .secondary)
        case .need: icon(.question, Tone.attention.mark)
        case .notice: icon(.bell)
        case .compact: icon(.note)
        case .more: Color.clear.frame(height: 1)
        }
    }

    private func icon(_ icon: OwnIcon, _ color: Color = .secondary) -> some View {
        IconPicture(icon.drawn, color, size: 14)
    }

    private func symbol(_ name: String, _ color: Color) -> some View {
        Image(systemName: name).font(.caption.weight(.bold)).foregroundStyle(color).accessibilityHidden(true)
    }
}

/// One entry: in the turn above it, which is open, or outside of any.
private struct EntryRow: View {
    let entry: Activity
    let lasted: Int?
    let moment: Moment
    var isOutside = false

    var body: some View {
        let isState = entry.kind == .state
        let what = Texts.activity(entry, in: moment.zone)
        let more = joined(
            isState ? what : nil, entry.isInferred && isState ? "a guess" : nil,
            lasted.map { "for \(Texts.silence($0))" })
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            Text(Texts.clock(entry.time, in: moment.zone)).quiet().monospacedDigit()
            // An outline for a guess, and for what changed nothing.
            Dot(
                (isOutside ? .neutral : Tone(entry)).mark,
                isOutline: isOutside || entry.isInferred || !entry.changesState
            ).asLetter()
            VStack(alignment: .leading, spacing: 2) {
                Text(isState ? Texts.state(entry) : what)
                    .font(.subheadline)
                    .foregroundStyle(isOutside ? .secondary : .primary)
                if !more.isEmpty { Text(more).quiet(lines: 3) }
                if !entry.moreInTimeline.isEmpty { Text(entry.moreInTimeline).quiet(lines: 12) }
            }
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 5)
        .accessibilityElement(children: .combine)
    }
}
