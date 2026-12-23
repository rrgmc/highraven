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
        if session.state == .error || session.status.kind == .pullBlocked { return Tone.bad.mark }
        // Not while a failed check waits beside the work: the session may fix it.
        if session.forge.hasFailingChecks && session.statusAfterWork?.kind != .pullBlocked { return Tone.bad.mark }
        return session.state == .needsInput ? Tone.attention.mark : nil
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

/// The question, else the step that it works on, else the summary.
private struct Doing: View {
    let session: Session
    let settings: SessionListSettings
    let moment: Moment

    var body: some View {
        if let (icon, text) = what {
            // A question that can wait does not stand out.
            let waits = icon == .question && session.state == .needsInput
            IconLine(icon: icon, tint: waits ? Tone.attention.mark : .secondary) {
                Text(text)
                    .font(.subheadline)
                    .foregroundStyle(waits ? .primary : .secondary)
                    .atMost(2)
            }
        }
    }

    private var what: (OwnIcon, String)? {
        if session.state == .needsInput || session.asksMeanwhile, let needs = session.needs,
            !needs.message.isEmpty || needs.isPlan, let question = session.askText
        {
            return (.question, question)
        }
        if settings.tasks, let step = session.stepText(moment) { return (.tasks, step) }
        return settings.summaries && !session.summary.isEmpty ? (.summary, session.summary) : nil
    }
}

/// Where it is, but for what its groups say already, and how full its context is.
private struct PlaceLine: View {
    let session: Session
    let settings: SessionListSettings

    var body: some View {
        Flow {
            if !settings.group.contains(.project) { FieldPill(.project, session.project) }
            if !settings.group.contains(.machine) { FieldPill(.machine, session.machine) }
            if !settings.group.contains(.account) { FieldPill(.account, session.account) }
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
