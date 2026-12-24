import Board
import Meaning
import SwiftUI

/// Every session that can be tapped: a card, a short row, or a row of a view. A tap opens its details.
///
/// A long press has the menu of a session (docs/mobile.md, "A session").
struct SessionButton<Content: View>: View {
    let session: Session
    /// Its details are open beside the list.
    var isSelected = false
    @ViewBuilder var content: Content
    @Environment(\.parts) private var parts

    var body: some View {
        Button {
            parts?.open(session)
        } label: {
            VStack(alignment: .leading, spacing: 0) {
                content
                if parts?.marks.underWay(session.id) != nil {
                    ChangeUnderWay(sessionId: session.id).padding([.horizontal, .bottom], 16)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .contentShape(.rect)
        }
        .buttonStyle(Tappable(isSelected: isSelected))
        .accessibilityAddTraits(isSelected ? .isSelected : [])
        .accessibilityHint("Opens the details")
        .modifier(WithSessionMenu(session: session))
    }
}

/// Says that it is touched or selected with its ground, as a row of a list does.
struct Tappable: ButtonStyle {
    var isSelected = false

    func makeBody(configuration: Configuration) -> some View {
        configuration.label.background {
            if configuration.isPressed {
                Color(.systemFill)
            } else if isSelected {
                Color.accentColor.opacity(0.18)
            }
        }
    }
}

/// A session in a view: what the desktop's row has, in lines of their own (docs/mobile.md, "A session's
/// row").
struct SessionRow: View {
    let session: Session
    let settings: SessionListSettings
    let moment: Moment
    @Environment(\.symbolLook) private var symbolLook

    var body: some View {
        let _ = drawn("row")
        let look = settings.symbols.over(symbolLook)
        let isFaded = session.isStale || session.state == .ended
        RowLines {
            Flow {
                StatusBadge(session: session, look: look)
                if let after = session.statusAfterWork { AfterWorkBadge(status: after, look: look) }
                AttentionBadges(session: session)
                if settings.tasks { UnfinishedBadge(session: session) }
            }
            .layoutValue(key: RowLines.Part.self, value: .badges)

            if settings.times, let then = session.lastEventAt {
                Text(moment.age(then))
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .accessibilityLabel(moment.isJustNow(then) ? "just now" : "\(moment.age(then)) ago")
                    .layoutValue(key: RowLines.Part.self, value: .age)
            }

            VStack(alignment: .leading, spacing: 4) {
                Text(session.shownTitle)
                    .font(.subheadline.weight(.semibold))
                    .foregroundStyle(isFaded ? .secondary : .primary)
                    .atMost(2)
                Doing(session: session, settings: settings, moment: moment)
            }
            .layoutValue(key: RowLines.Part.self, value: .text)

            PlaceLine(session: session, settings: settings)
                .layoutValue(key: RowLines.Part.self, value: .place)

            BriefLine(session: session, settings: settings, moment: moment)
                .layoutValue(key: RowLines.Part.self, value: .rest)
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 10)
        .overlay(alignment: .leading) { edge?.frame(width: 4) }
    }

    /// A colour at the row's beginning, for what the badges say too.
    private var edge: Color? {
        if session.state == .error && !session.isSetAside || session.status.kind == .pullBlocked { return Tone.bad.mark }
        // Not while a failed check waits beside the work: the session may fix it.
        if session.forge.hasFailingChecks && session.statusAfterWork?.kind != .pullBlocked { return Tone.bad.mark }
        return session.state == .needsInput && !session.isSetAside ? Tone.attention.mark : nil
    }
}

/// A line of what happens, with an icon that says of what kind it is beside the first line of its text. The
/// icons of a row are in one column. VoiceOver has the text alone.
private struct IconLine<Content: View>: View {
    let icon: OwnIcon
    let tint: Color
    @ViewBuilder var content: Content

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
            IconPicture(icon.drawn, tint, size: 14)
                .alignmentGuide(.firstTextBaseline) { $0[.bottom] - $0.height * 0.14 }
            content
        }
    }
}

/// Why it failed or the question, else how far it is and what it works on, else the summary. What it
/// reported leaves the summary there, below it. No setting of a view hides the first two.
private struct Doing: View {
    let session: Session
    let settings: SessionListSettings
    let moment: Moment

    var body: some View {
        if let failure = session.failureText(moment) {
            let colour = session.isSetAside ? Color.secondary : Tone.bad.mark
            line(.failure, failure, tint: colour, ink: colour)
        } else if let question {
            // A question that can wait, or that is set aside, does not stand out.
            let waits = session.state == .needsInput && !session.isSetAside
            // Most of the others can be read whole without opening the session.
            line(
                .question, question, tint: waits ? Tone.attention.mark : .secondary,
                ink: waits ? Color.primary : Color.secondary, lines: waits ? 4 : 2)
        } else {
            let progress = settings.tasks ? session.shownProgress : nil
            if let progress { ProgressLine(progress: progress, moment: moment) }
            if settings.summaries, !session.summary.isEmpty, progress?.isReport != false {
                line(.summary, session.summary, tint: .secondary, ink: Color.secondary)
            }
        }
    }

    private func line(
        _ icon: OwnIcon, _ text: String, tint: Color, ink: Color, lines: Int = 2
    ) -> some View {
        IconLine(icon: icon, tint: tint) { Text(text).font(.subheadline).foregroundStyle(ink).atMost(lines) }
    }

    private var question: String? {
        guard session.state == .needsInput || session.asksMeanwhile, let needs = session.needs,
            !needs.message.isEmpty || needs.isPlan
        else { return nil }
        return session.askText(moment)
    }
}

/// A bar where a percentage is known, and the words that say the same.
private struct ProgressLine: View {
    let progress: ShownProgress
    let moment: Moment
    /// From the line that the letters stand on to the bar, which so is at the middle of the small ones.
    @ScaledMetric(relativeTo: .subheadline) private var lift = 2.0

    var body: some View {
        IconLine(icon: .tasks, tint: .secondary) {
            if let percent = progress.percent {
                Meter(percent: percent, isOld: progress.isOld)
                    .frame(width: 48)
                    .alignmentGuide(.firstTextBaseline) { [lift] in $0[.bottom] + lift }
            }
            Text(progress.text(moment))
                .font(.subheadline)
                .foregroundStyle(.secondary)
                .atMost(2)
                .accessibilityLabel(progress.spoken(moment))
        }
    }
}

/// Where it is, but for what its groups say already, and how full its context is.
private struct PlaceLine: View {
    let session: Session
    let settings: SessionListSettings

    private var pills: [PillOwner] {
        session.pillOwners.filter { pill in !settings.group.contains { $0.rawValue == pill.field.rawValue } }
    }

    var body: some View {
        Flow {
            ForEach(pills, id: \.self) { FieldPill($0.field, $0.name) }
            if session.category.id != 0 && !settings.group.contains(.category) {
                CategoryMark(category: session.category)
            }
            if settings.context, let tokens = session.tokens, tokens.context > 0 { ContextSize(tokens: tokens) }
        }
    }
}

private struct ContextSize: View {
    let tokens: Tokens

    var body: some View {
        let count = Texts.tokens(tokens.context)
        let text = tokens.window > 0 ? "\(count) · \(Texts.percent(tokens.context, of: tokens.window))" : count
        let spoken = "\(text) tokens in the context"
        let tone = Tone(tokens)
        if tone == .neutral {
            Text(text).quiet().accessibilityLabel(spoken)
        } else {
            Badge(text, tone, form: .outlined, spoken: spoken)
        }
    }
}

/// "shop · search  #12 open  +2  3 passed", or only one half of it.
private struct BriefLine: View {
    let session: Session
    let settings: SessionListSettings
    let moment: Moment

    var body: some View {
        let brief = session.repoBrief(
            repositories: settings.repositories, pulls: settings.pulls, now: moment.now)
        if let brief {
            IconLine(icon: .branch, tint: .secondary) {
                Flow {
                    if settings.repositories {
                        // As high as a badge, which has 2 above and below its text.
                        Text(joined(brief.line.name, brief.line.branch)).quiet().padding(.vertical, 1)
                    }
                    if settings.pulls { pulls(brief) }
                }
            }
        }
    }

    @ViewBuilder
    private func pulls(_ brief: RepoBrief) -> some View {
        if let pull = brief.pull {
            PullBadge(pull: pull)
            others(brief)
            if pull.isOpen, let checks = pull.checks {
                ChecksBrief(checks: checks, polledAt: pull.polledAt, now: moment.now)
            }
        } else if let commit = brief.line.status?.commit, let checks = commit.checks {
            ChecksBrief(checks: checks, polledAt: commit.polledAt, now: moment.now)
            others(brief)
        } else {
            others(brief)
        }
    }

    /// Before the checks, whose text can take the rest of the line.
    @ViewBuilder
    private func others(_ brief: RepoBrief) -> some View {
        if brief.others > 0 {
            Text("+\(brief.others)")
                .quiet()
                .accessibilityLabel("and \(counted(brief.others, "more pull request", "more pull requests"))")
        }
    }
}

struct PullBadge: View {
    let pull: PullStatus

    var body: some View { Badge("#\(pull.number) \(pull.stateText)", Tone(pull)) }
}

/// The bar, what is wrong or goes on, and the time left.
private struct ChecksBrief: View {
    let checks: Checks
    let polledAt: Instant?
    let now: Instant

    var body: some View {
        let text = checks.brief(polledAt: polledAt, now: now)
        if !text.isEmpty {
            HStack(spacing: 6) {
                ChecksBar(checks: checks).frame(width: 48)
                Text(text).quiet()
            }
        }
    }
}
