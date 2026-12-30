import Meaning
import SwiftUI

/// A row of a session's timeline: a day with how it was spent, or something that happened.
struct TimelineRow: View {
    let row: Timeline.Row
    let moment: Moment

    var body: some View {
        switch row {
        case .day(let day): DayRow(day: day, moment: moment)
        case .entry(let one): EntryRow(entry: one.entry, waited: one.waited, moment: moment)
        case .look: LookedHere()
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
            Dot(spent.color, shape: .square)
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

/// A pull request opens in the browser when its address is a plain one.
private struct EntryRow: View {
    let entry: Activity
    let waited: Int?
    let moment: Moment
    @Environment(\.parts) private var parts
    /// The marks grow with the text.
    @ScaledMetric(relativeTo: .caption) private var markWidth = 16.0

    var body: some View {
        if entry.kind == .pull && mayOpen(.pullRequest, entry.pull) {
            Button {
                parts?.links.open(.pullRequest, entry.pull)
            } label: {
                HStack(spacing: 8) {
                    content
                    Image(systemName: "arrow.up.right.square").foregroundStyle(.secondary).accessibilityHidden(true)
                }
                .padding(.trailing, 16)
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
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            Text(Texts.clock(entry.time, in: moment.zone)).quiet().monospacedDigit()
            mark.frame(width: markWidth).alignmentGuide(.firstTextBaseline) { $0[.bottom] - 2 }
            VStack(alignment: .leading, spacing: 2) {
                // There is no tooltip with the rest.
                Text(entry.timelineText(in: moment.zone))
                    .font(.subheadline)
                    .foregroundStyle(isLoud ? .primary : .secondary)
                    .atMost(6)
                if let waited { Text(Texts.waited(waited)).quiet() }
            }
            .multilineTextAlignment(.leading)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 6)
        .accessibilityElement(children: .combine)
    }

    /// What I read first.
    private var isLoud: Bool {
        switch entry.kind {
        case .summary, .need, .state, .stuck: true
        default: false
        }
    }

    @ViewBuilder
    private var mark: some View {
        switch entry.kind {
        case .summary: icon(.summary)
        case .steps: symbol("checkmark", Tone.good.mark)
        case .pull: icon(.branch)
        case .tag: symbol("tag", .secondary)
        case .need: entry.failure == nil ? icon(.question, Tone.attention.mark) : icon(.failure, Tone.bad.mark)
        case .state: entry.state == .error ? icon(.failure, Tone.bad.mark) : icon(.question, Tone.attention.mark)
        case .stuck: icon(.failure, Tone.attention.mark)
        case .notice: icon(.bell)
        case .compact: icon(.note)
        // It is no work.
        case .start, .end: Dot(Tone.neutral.mark, isOutline: true)
        }
    }

    private func icon(_ icon: OwnIcon, _ color: Color = .secondary) -> some View {
        IconPicture(icon.drawn, color, size: 14)
    }

    private func symbol(_ name: String, _ color: Color) -> some View {
        Image(systemName: name).font(.caption.weight(.bold)).foregroundStyle(color).accessibilityHidden(true)
    }
}
