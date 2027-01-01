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
    /// Behind it, while it is neither touched nor selected.
    var ground: RowGround?
    /// When its highlight fades. Nil for one that stays.
    var fading: Fading?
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
        .buttonStyle(Tappable(isSelected: isSelected, ground: ground, fading: fading))
        .accessibilityAddTraits(isSelected ? .isSelected : [])
        .accessibilityHint("Opens the details")
        .modifier(WithSessionMenu(session: session))
    }
}

/// Says that it is touched or selected with its ground, as a row of a list does.
struct Tappable: ButtonStyle {
    var isSelected = false
    var ground: RowGround?
    var fading: Fading?

    func makeBody(configuration: Configuration) -> some View {
        configuration.label.background {
            if configuration.isPressed {
                Color(.systemFill)
            } else if isSelected {
                Color.accentColor.opacity(0.18)
            } else if let ground {
                if ground.isLatest, let fading { FadingGround(ground: ground, fading: fading) } else { ground.fill() }
            }
        }
    }
}

/// What the highlight of a last active session goes by.
struct Fading: Hashable {
    /// The last activity.
    var since: Instant?
    /// The moment at which the time stands still, as without a connection.
    var still: Instant?

    func strength(at now: Instant) -> Double { Highlight.strength(at: age(at: now)) }

    /// In seconds.
    fileprivate func age(at now: Instant) -> Double {
        guard let since else { return .infinity }
        return Double((still ?? now).milliseconds - since.milliseconds) / 1000
    }
}

/// Fades by itself, as the rows are drawn again only every few seconds.
private struct FadingGround: View {
    let ground: RowGround
    let fading: Fading
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.scenePhase) private var phase
    @Environment(\.accessibilityReduceMotion) private var hasLessMotion
    @State private var strength: Double?

    private struct Key: Hashable {
        var fading: Fading
        var phase: ScenePhase
    }

    private var now: Instant { fixedNow ?? Instant(.now) }

    var body: some View {
        ground.fill(strength ?? fading.strength(at: now))
            // Again when the app comes back, as nothing goes on without it.
            .task(id: Key(fading: fading, phase: phase)) { await fade() }
    }

    private func fade() async {
        strength = fading.strength(at: now)
        if strength == 0 || fading.still != nil || fixedNow != nil { return }
        let wait = Highlight.stays - fading.age(at: now)
        if wait > 0 { try? await Task.sleep(for: .seconds(wait)) }
        if Task.isCancelled { return }
        let left = Highlight.stays + Highlight.fades - fading.age(at: now)
        withAnimation(hasLessMotion || left <= 0 ? nil : .linear(duration: left)) { strength = 0 }
    }
}

/// A session in a view: what the desktop's row has, in lines of their own (docs/mobile.md, "A session's
/// row"). `list` says which parts it has. No look hides the title, a question, a failure, the badges that ask
/// for a look, or the edge, which only the rows of all lists can leave out.
struct SessionRow: View {
    let session: Session
    let list: ListLook
    let moment: Moment
    /// That it sent a short while ago.
    var notice: Notice?
    /// How large the picture of the project is, beside one line and beside two: no row is higher for it. It grows
    /// with the text, but leaves room for it.
    @ScaledMetric(relativeTo: .subheadline) private var small = 18.0
    @ScaledMetric(relativeTo: .subheadline) private var large = 36.0

    var body: some View {
        let _ = drawn("row")
        lines
            .padding(.horizontal, 16)
            .padding(.vertical, list.rows.spacing.padding)
            .overlay(alignment: .leading) { edge?.frame(width: 4) }
    }

    private func picture(of project: String, side: Double) -> some View {
        // The pill says it too.
        ProjectPicture(
            project: project, side: side, isSpoken: !list.pills(of: session).contains { $0.level == .project })
    }

    private var lines: some View {
        let look = list.look
        return RowLines {
            if look.isTitleBeside {
                HStack(alignment: .firstTextBaseline, spacing: 8) {
                    // Only here, so that the other lines have the whole width.
                    if let project = list.picture(of: session) {
                        let side = min(small, 30)
                        picture(of: project, side: side)
                            .frame(height: 0)
                            // At the middle of the small letters, and no row is higher for it.
                            .alignmentGuide(.firstTextBaseline) { $0[VerticalAlignment.center] + side * 5 / 18 }
                    }
                    StatusBadge(session: session, look: look)
                        // At the middle of the small letters.
                        .alignmentGuide(.firstTextBaseline) { $0[VerticalAlignment.center] + 5 }
                    title.frame(maxWidth: .infinity, alignment: .leading)
                    age
                }
                .layoutValue(key: RowLines.Part.self, value: .whole)
                Flow {
                    marks
                    PlaceParts(session: session, list: list)
                }
                .layoutValue(key: RowLines.Part.self, value: .badges)
                VStack(alignment: .leading, spacing: 4) { Doing(session: session, list: list, moment: moment) }
                    .layoutValue(key: RowLines.Part.self, value: .text)
            } else {
                if let project = list.picture(of: session) {
                    picture(of: project, side: min(large, 54)).layoutValue(key: RowLines.Part.self, value: .picture)
                }
                Flow {
                    StatusBadge(session: session, look: look)
                    marks
                }
                .layoutValue(key: RowLines.Part.self, value: .badges)
                age.layoutValue(key: RowLines.Part.self, value: .age)
                title.layoutValue(key: RowLines.Part.self, value: .title)
                VStack(alignment: .leading, spacing: 4) { Doing(session: session, list: list, moment: moment) }
                    .layoutValue(key: RowLines.Part.self, value: .text)
                Flow { PlaceParts(session: session, list: list) }
                    .layoutValue(key: RowLines.Part.self, value: .place)
            }
            BranchLines(session: session, look: look, moment: moment)
                .layoutValue(key: RowLines.Part.self, value: .rest)
        }
    }

    private var title: some View {
        let isFaded = session.isStale || session.state == .ended || session.attention?.isDimmed == true
        return HStack(alignment: .firstTextBaseline, spacing: 6) {
            RowTitle(session: session, project: list.projectAtTitle(of: session), moment: moment)
                .foregroundStyle(isFaded ? .secondary : .primary)
            if let notice { NoticeBell(notice: notice, moment: moment) }
        }
    }

    @ViewBuilder
    private var marks: some View {
        AttentionBadges(session: session)
        CountBadge(session: session, look: list.look, moment: moment)
    }

    @ViewBuilder
    private var age: some View {
        if list.look.lastActivity, let then = session.lastEventAt {
            Text(moment.age(then))
                .font(.caption)
                .foregroundStyle(.secondary)
                .lineLimit(1)
                .fixedSize()
                .accessibilityLabel(moment.isJustNow(then) ? "just now" : "\(moment.age(then)) ago")
        }
    }

    /// A color at the row's beginning, for what the badges say too.
    private var edge: Color? {
        if !list.rows.edges { return nil }
        if session.state == .error && !session.isLeftOut || isBlocked && !session.isApart { return Tone.bad.mark }
        return session.state == .needsInput && !session.isLeftOut ? Tone.attention.mark : nil
    }

    private var isBlocked: Bool {
        // Not while the session goes on, as it may see to it.
        if let work = session.work, work.kind == .pullBlocked { return work.isLeft }
        return session.forge.hasFailingChecks
    }
}

/// Bold, so that it is found at a glance. While the session has news that I have not seen, which `unseen_since`
/// alone says, the badge "New" is after it (docs/design.md, "A session's line"). Between them stand the project,
/// where its layout has it there, and the icons of its level and its switches: they take no line of their own, and
/// stay where they are once the session is seen.
private struct RowTitle: View {
    let session: Session
    let project: RowPill?
    let moment: Moment
    @Environment(\.dynamicTypeSize) private var size

    var body: some View {
        let title = Text(session.shownTitle).font(.subheadline.bold()).atMost(2)
        let hasIcons = session.attention != nil || !session.switches.isEmpty
        if session.isUnseen || project != nil || hasIcons {
            BesideTitle(mayGrow: size.isAccessibilitySize) {
                title.accessibilityLabel(
                    session.isUnseen ? "\(session.shownTitle), \(Texts.unseen)" : session.shownTitle)
                if let project {
                    FieldPill(.project, project.value, isIcon: project.isIcon, isPlain: true)
                        .layoutValue(key: BesideTitle.IsLasting.self, value: true)
                }
                if hasIcons {
                    HStack(alignment: .firstTextBaseline, spacing: 6) {
                        AttentionIcons(session: session, moment: moment)
                    }
                    .layoutValue(key: BesideTitle.IsLasting.self, value: true)
                }
                if session.isUnseen { NewBadge().accessibilityHidden(true) }
            }
        } else {
            title
        }
    }
}

/// Stronger than the other badges, to find at a glance.
private struct NewBadge: View {
    var body: some View {
        Text(Texts.newBadge)
            .font(.caption.weight(.semibold))
            .lineLimit(1)
            .fixedSize()
            .foregroundStyle(.white)
            .padding(.horizontal, 6)
            .padding(.vertical, 1)
            .background(Color.news, in: RoundedRectangle(cornerRadius: 6))
    }
}

/// A title, and after it what is beside its first line: its project, its icons and the badge "New". The badge makes no
/// row higher, or all rows below would move once the session is seen: a title that has no room beside it is cut.
/// With the largest text sizes that would leave little of it, so there it `mayGrow`.
private struct BesideTitle: Layout {
    /// Of what stays when the session is seen: the title may wrap for it.
    struct IsLasting: LayoutValueKey {
        static let defaultValue = false
    }

    let mayGrow: Bool
    private static let gap = 6.0
    /// Of the line of the title, for the project. The icons do not get smaller.
    private static let most = 0.35

    private func sizes(_ width: CGFloat?, _ subviews: Subviews) -> (title: CGSize, after: [CGSize], whole: CGSize) {
        let after = subviews.dropFirst().map { view in
            let wanted = view.sizeThatFits(.unspecified)
            guard let width, view[IsLasting.self], wanted.width > width * Self.most else { return wanted }
            return view.sizeThatFits(ProposedViewSize(width: width * Self.most, height: nil))
        }
        func room(_ sizes: [CGSize]) -> CGFloat? {
            width.map { max(0, $0 - sizes.reduce(0) { $0 + $1.width + Self.gap }) }
        }
        let lasting = zip(subviews.dropFirst(), after).filter { $0.0[IsLasting.self] }.map(\.1)
        let alone = subviews[0].sizeThatFits(ProposedViewSize(width: room(lasting), height: nil))
        let title = subviews[0].sizeThatFits(ProposedViewSize(width: room(after), height: mayGrow ? nil : alone.height))
        let whole = CGSize(
            width: after.reduce(title.width) { $0 + $1.width + Self.gap }, height: mayGrow ? title.height : alone.height
        )
        return (title, after, whole)
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        sizes(proposal.width, subviews).whole
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        let (title, after, _) = sizes(bounds.width, subviews)
        let place = ProposedViewSize(title)
        subviews[0].place(at: bounds.origin, proposal: place)
        // On the line of the first letters.
        let line = subviews[0].dimensions(in: place)[.firstTextBaseline]
        var x = bounds.minX + title.width
        for (view, size) in zip(subviews.dropFirst(), after) {
            let own = view.dimensions(in: ProposedViewSize(size))[.firstTextBaseline]
            view.place(at: CGPoint(x: x + Self.gap, y: bounds.minY + line - own), proposal: ProposedViewSize(size))
            x += Self.gap + size.width
        }
    }

    /// The bell stands beside the first line.
    func explicitAlignment(
        of guide: VerticalAlignment, in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews,
        cache: inout ()
    ) -> CGFloat? {
        subviews[0].dimensions(in: ProposedViewSize(sizes(bounds.width, subviews).title))[guide]
    }
}

/// Beside the first line of the title.
private struct NoticeBell: View {
    let notice: Notice
    let moment: Moment

    var body: some View {
        IconPicture(OwnIcon.bell.drawn, .notified, size: 14)
            .alignmentGuide(.firstTextBaseline) { $0[.bottom] - $0.height * 0.14 }
            .accessibilityElement()
            .accessibilityLabel("Sent a notification: \(said)")
    }

    private var said: String {
        let age = notice.time.map { moment.isJustNow($0) ? "just now" : "\(moment.age($0)) ago" }
        return [NoticeText.heading(kind: notice.kind, reason: notice.reason), age ?? ""]
            .filter { !$0.isEmpty }.joined(separator: ", ")
    }
}

extension RowsLook.Spacing {
    /// Above and below a row.
    fileprivate var padding: Double {
        switch self {
        case .tight: 10
        case .medium: 14
        case .wide: 18
        }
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
/// reported leaves the summary there, below it. No look hides the first two. My note has the place of the
/// summary, and stays below all the others, as it says why the session has its level.
private struct Doing: View {
    let session: Session
    let list: ListLook
    let moment: Moment

    private var look: SessionLook { list.look }

    var body: some View {
        if let failure = session.failureText(moment) {
            let color = session.isLeftOut ? Color.secondary : Tone.bad.mark
            line(.failure, failure, tint: color, ink: color)
        } else if let question {
            // A question that can wait, or that does not count, does not stand out.
            let waits = session.state == .needsInput && !session.isLeftOut
            // Most of the others can be read whole without opening the session.
            line(
                .question, question, tint: waits ? Tone.attention.mark : .secondary,
                ink: waits ? Color.primary : Color.secondary, lines: waits ? 4 : 2)
        } else {
            let progress = look.progressLine(of: session, now: moment.now)
            if let progress {
                ProgressLine(progress: progress, list: list, moment: moment)
            }
            if look.showsSummary(below: progress), note == nil, !session.summary.isEmpty {
                line(.summary, oneLine(session.summary), tint: .secondary, ink: Color.secondary)
            }
        }
        if look.summary, let note {
            // The icon of the level says it to VoiceOver, also where no summaries show.
            line(.note, joined(note, moment.age(session.attention?.since)), tint: .secondary, ink: Color.secondary)
                .accessibilityHidden(true)
        }
    }

    private var note: String? { session.attention?.note.nonEmpty }

    private func line(
        _ icon: OwnIcon, _ text: String, tint: Color, ink: Color, lines: Int = 2
    ) -> some View {
        IconLine(icon: icon, tint: tint) { Text(text).font(.subheadline).foregroundStyle(ink).atMost(lines) }
    }

    private var question: String? {
        session.hasQuestion ? session.askText(moment) : nil
    }
}

/// The bars where a percentage or the steps are known, and the words that say the same, or only their numbers. Where
/// the numbers do not fit beside the bar, as with large text, all but the percentage goes below it.
private struct ProgressLine: View {
    private static let usual = 60.0
    private static let gap = 6.0

    let progress: ShownProgress
    let list: ListLook
    let moment: Moment
    @Environment(\.dynamicTypeSize) private var size
    /// From the line that the letters stand on to the bar, which so is at the middle of the small ones.
    @ScaledMetric(relativeTo: .subheadline) private var lift = 2.0

    private var hasStep: Bool { list.look.progress == .line }

    var body: some View {
        IconLine(icon: .tasks, tint: .secondary) {
            if progress.percent != nil || !progress.steps.isEmpty {
                // The first one whose ideal width fits.
                ViewThatFits(in: .horizontal) {
                    beside
                    below
                }
            } else {
                words(progress.markedText(moment, hasStep: hasStep), lines: 2)
            }
        }
    }

    /// Its ideal width is what the numbers need in one line. The step after them may wrap.
    private var beside: some View {
        let isWide = list.look.wideBars
        // What a list keeps for its widest numbers.
        let kept = isWide && !hasStep ? list.numbersWidth : nil
        let needed = max(WidestNumbers.width(of: progress, size: size), kept ?? 0)
        // A wide bar has half of the line where the step is beside it.
        let ideal = isWide && hasStep ? max(Self.usual, needed) : Self.usual
        return HStack(alignment: .firstTextBaseline, spacing: Self.gap) {
            bar.frame(minWidth: Self.usual, idealWidth: ideal, maxWidth: isWide ? .infinity : Self.usual)
            words(progress.markedText(moment, hasStep: hasStep), lines: 2)
                .frame(
                    minWidth: kept == nil ? nil : needed, idealWidth: needed,
                    maxWidth: kept == nil ? .infinity : needed, alignment: .leading
                )
                .layoutPriority(kept == nil ? 0 : 1)
        }
    }

    /// One line of text, so that the row is no higher than with two beside the bar, which is as wide as in the other
    /// rows.
    private var below: some View {
        let parts = progress.markedParts(moment, hasStep: hasStep)
        let isWide = list.look.wideBars
        return VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: Self.gap) {
                bar.frame(minWidth: Self.usual, maxWidth: isWide ? .infinity : Self.usual)
                // Without a percentage it only makes the line as high as the others.
                Text(parts.share ?? AttributedString("\u{200B}"))
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
                    // All wide bars of a list have half of the line.
                    .frame(maxWidth: isWide ? .infinity : nil, alignment: .leading)
                    .accessibilityHidden(true)
            }
            words(parts.rest, lines: 1)
        }
    }

    private var bar: some View {
        ProgressBars(progress: progress, look: .row)
            // One bar is 6 high, and stands that far above the line. Two are around the same middle.
            .alignmentGuide(.firstTextBaseline) { [lift] in $0[VerticalAlignment.center] + 3 + lift }
    }

    private func words(_ text: AttributedString, lines: Int) -> some View {
        Text(text)
            .font(.subheadline)
            .foregroundStyle(.secondary)
            .atMost(lines)
            .accessibilityLabel(progress.spoken(moment, hasStep: hasStep))
    }
}

/// Of one list, for wide bars without the text beside them: what its widest numbers need. The bars then all end at
/// one place. While the list is open they only get shorter, so that a session that begins or ends does not move them
/// each time.
@MainActor
final class WidestNumbers {
    private var look: SessionLook?
    private var size: DynamicTypeSize?
    private var width = 0.0

    /// The look of the list with that width. Every row counts, and not only those in sight.
    func measured(
        _ list: ListLook, for rows: [SessionList.Row], moment: Moment, size: DynamicTypeSize
    ) -> ListLook {
        let look = list.look
        if !look.wideBars || look.progress != .numbers { return list }
        if self.look != look || self.size != size { (self.look, self.size, width) = (look, size, 0) }
        for case .session(let session, _) in rows {
            guard let progress = look.progressLine(of: session, now: moment.now) else { continue }
            width = max(width, Self.width(of: progress, size: size))
        }
        var measured = list
        measured.numbersWidth = width
        return measured
    }

    /// Of its numbers in one line.
    static func width(of progress: ShownProgress, size: DynamicTypeSize) -> Double {
        let traits = UITraitCollection(preferredContentSizeCategory: UIContentSizeCategory(size))
        let usual = UIFont.preferredFont(forTextStyle: .subheadline, compatibleWith: traits)
        // The numbers that stand out are the widest.
        let font = UIFont.systemFont(ofSize: usual.pointSize, weight: .semibold)
        return (progress.numbers as NSString).size(withAttributes: [.font: font]).width.rounded(.up)
    }
}

/// Where it is, but for what its groups say already, and how full its context is.
private struct PlaceParts: View {
    let session: Session
    let list: ListLook

    var body: some View {
        ForEach(list.pills(of: session), id: \.level) { pill in
            if let field = pill.field { FieldPill(field, pill.value, isIcon: pill.isIcon) }
        }
        if session.category.id != 0 && !list.group.contains(.category) {
            CategoryMark(category: session.category)
        }
        if let tokens = session.tokens, list.look.shows(tokens) { ContextSize(tokens: tokens) }
    }
}

extension SessionLook {
    fileprivate func shows(_ tokens: Tokens) -> Bool {
        switch context {
        case .pie: tokens.context > 0
        case .from80: tokens.context > 0 && Tone(tokens) != .neutral
        case .hidden: false
        }
    }
}

/// A pie with the percentage, or only the tokens where the window is not known. The details have both.
private struct ContextSize: View {
    let tokens: Tokens

    var body: some View {
        let count = Texts.tokens(tokens.context)
        if tokens.window > 0 {
            let percent = Texts.percent(tokens.context, of: tokens.window)
            HStack(spacing: 4) {
                Pie(share: Double(tokens.context) / Double(tokens.window), tone: Tone(tokens))
                Text(percent).quiet()
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("\(count) · \(percent) tokens in the context")
        } else {
            Text(count).quiet().accessibilityLabel("\(count) tokens in the context")
        }
    }
}

/// A line for each branch, or one for all of them. A summary of the pull requests is above them.
private struct BranchLines: View {
    let session: Session
    let look: SessionLook
    let moment: Moment

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            if look.pulls == .summary, let summary = session.pullsSummary(now: moment.now) {
                PullsSummaryLine(summary: summary)
            }
            if let branches = session.branches(look, now: moment.now) {
                ForEach(branches.lines.indices, id: \.self) { at in
                    let isLast = at == branches.lines.count - 1
                    BranchLine(
                        line: branches.lines[at], look: look, moment: moment, more: isLast ? branches.more : 0,
                        problems: branches.problems)
                }
            } else if let brief = session.repoBrief(look, now: moment.now) {
                BriefLine(brief: brief, look: look, moment: moment)
            }
        }
    }
}

/// "shop · search", as high as a badge, which has 2 above and below its text.
private struct BranchName: View {
    let line: RepoLine

    var body: some View { Text(joined(line.name, line.branch)).quiet().padding(.vertical, 1).faded(line.isFaded) }
}

/// A branch with all its pull requests, its tags and its checks: "shop · search  #12 open  3 passed  +5 more".
private struct BranchLine: View {
    let line: RepoLine
    let look: SessionLook
    let moment: Moment
    /// How many others have no line, and how many of those have a problem.
    let more: Int
    let problems: Int

    var body: some View {
        IconLine(icon: .branch, tint: .secondary) {
            Flow {
                BranchName(line: line)
                Forge(line: line, look: look, now: moment.now)
                if more > 0 {
                    let text = "+\(more) more" + (problems > 0 ? ", \(problems) with a problem" : "")
                    (problems > 0 ? Text(text).foregroundStyle(Tone.bad.mark) : Text(text))
                        .quiet()
                        .accessibilityLabel("and \(text.dropFirst())")
                }
            }
        }
    }
}

/// What hinders it is in its badge, as it is why its line comes first.
private struct PullWithChecks: View {
    let pull: PullStatus
    let look: SessionLook
    let now: Instant

    var body: some View {
        let checks = pull.isOpen && look.shows(pull.checks) ? pull.checks : nil
        // The checks beside it say themselves that one failed.
        let problem = pull.problem == .checksFailed && checks != nil ? nil : pull.problem
        Badge("#\(pull.number) \(problem?.text ?? pull.stateText)", problem.map(Tone.init) ?? Tone(pull))
        if let checks { ChecksBrief(checks: checks, polledAt: pull.polledAt, now: now) }
    }
}

/// The pull requests, the tags and the commit of a branch.
private struct Forge: View {
    let line: RepoLine
    let look: SessionLook
    let now: Instant

    var body: some View {
        let items = line.items(inRow: true)
        ForEach(items.indices, id: \.self) { at in
            switch items[at] {
            case .pull(let pull):
                PullWithChecks(pull: pull, look: look, now: now)
            case .tag(let tag):
                Badge(tag.name, Tone(tag))
                if look.shows(tag.checks), let checks = tag.checks {
                    ChecksBrief(checks: checks, polledAt: tag.polledAt, now: now)
                }
            case .commit(let commit):
                if look.shows(commit.checks), let checks = commit.checks {
                    ChecksBrief(checks: checks, polledAt: commit.polledAt, now: now)
                }
            }
        }
    }
}

/// "shop · search  #12 open  +2  3 passed", or only one half of it.
private struct BriefLine: View {
    let brief: RepoBrief
    let look: SessionLook
    let moment: Moment

    private var hasName: Bool { look.branches == .oneLine }

    /// Without its name, a branch can have nothing left to show.
    private var isEmpty: Bool {
        !hasName && brief.pull == nil && brief.others == 0 && brief.line.status?.tags.isEmpty != false
            && !look.shows(brief.line.status?.commit?.checks)
    }

    var body: some View {
        if !isEmpty {
            IconLine(icon: .branch, tint: .secondary) {
                Flow {
                    if hasName { BranchName(line: brief.line) }
                    switch look.pulls {
                    case .all, .checksUnlessPassed: pulls
                    case .problems: problems
                    case .summary, .hidden: EmptyView()
                    }
                }
            }
        }
    }

    @ViewBuilder
    private var pulls: some View {
        if let pull = brief.pull {
            PullBadge(pull: pull)
            others
            if pull.isOpen, look.shows(pull.checks), let checks = pull.checks {
                ChecksBrief(checks: checks, polledAt: pull.polledAt, now: moment.now)
            }
        } else if let commit = brief.line.status?.commit, look.shows(commit.checks), let checks = commit.checks {
            ChecksBrief(checks: checks, polledAt: commit.polledAt, now: moment.now)
            others
        } else {
            others
        }
    }

    @ViewBuilder
    private var problems: some View {
        if let pull = brief.pull {
            PullWithChecks(pull: pull, look: look, now: moment.now)
        } else {
            Forge(line: brief.line, look: look, now: moment.now)
        }
        others
    }

    /// Before the checks, whose text can take the rest of the line.
    @ViewBuilder
    private var others: some View {
        if brief.others > 0 {
            Text("+\(brief.others)")
                .quiet()
                .accessibilityLabel("and \(counted(brief.others, "more pull request", "more pull requests"))")
        }
    }
}

/// One bar for the checks of all, "82%" and "~3 min", then "3 open", "2 in conflict", "2 merged". The bar is
/// first, so that the bars of all rows are at one place, under those of the progress.
private struct PullsSummaryLine: View {
    let summary: PullsSummary

    var body: some View {
        IconLine(icon: .pulls, tint: .secondary) {
            SummaryLine {
                if let checks = summary.checks {
                    ChecksBar(checks: checks).frame(width: 48).part(.bar)
                    Text("\(checks.percentDone)%").font(.footnote.weight(.semibold)).lineLimit(1).part(.percent)
                }
                if let left = summary.secondsLeft {
                    Text(Texts.checksLeft(seconds: left))
                        .font(.footnote)
                        .foregroundStyle(left <= 0 ? Tone.late.mark : Color.secondary)
                        .atMost(1)
                        .part(.timeLeft)
                }
                ForEach(summary.live, id: \.self) { group in
                    badge(group).part(group[0].isOpen && !group[0].isDraft ? .open : .otherLive)
                }
                ForEach(summary.waits, id: \.self) { wait in
                    Text(wait.text)
                        .font(.footnote)
                        .foregroundStyle(Tone(wait.kind).mark)
                        .lineLimit(1)
                        .part(SummaryPart(wait.kind))
                }
                ForEach(summary.tags, id: \.self) { Badge($0.name, Tone($0)).part(.tag) }
                ForEach(summary.over, id: \.self) { badge($0).part(.over) }
            }
            .clipped()
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(summary.spoken)
        }
    }

    private func badge(_ group: [PullStatus]) -> Badge { Badge(group.groupText, Tone(group[0])) }
}

extension View {
    fileprivate func part(_ part: SummaryPart) -> some View { layoutValue(key: SummaryLine.Part.self, value: part) }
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
        let text = checks.markedBrief(polledAt: polledAt, now: now)
        if !text.characters.isEmpty {
            HStack(spacing: 6) {
                ChecksBar(checks: checks).frame(width: 48)
                Text(text).quiet().accessibilityLabel(checks.spokenBrief(polledAt: polledAt, now: now))
            }
        }
    }
}
