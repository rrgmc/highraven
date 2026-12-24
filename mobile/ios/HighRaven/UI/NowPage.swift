import Board
import Meaning
import SwiftUI

/// Does anything wait for me? What depends on me as cards, then the rest in short rows.
struct NowPage: View {
    let state: BoardState
    let search: SessionSearch
    let look: BoardLook
    /// The ID of the session whose details are open beside it.
    var selected: String?
    @State private var touch = Touch()
    @State private var newest = Memo<Key, NowList>()
    @State private var held = Held<NowList>()

    private struct Key: Equatable {
        var sessions: [Session]
        var search: SessionSearch
    }

    var body: some View {
        AtMoment(state: state) { moment in
            let newest = newest(Key(sessions: state.data.sessions, search: search)) {
                NowList(state.data.sessions.filter(search.matches))
            }
            // A card does not move under the finger, and neither does what it says.
            let shown = held.take(newest, isHeld: touch.isOn)
            KeptScroll(name: Place.now.rawValue, look: look, touch: touch) {
                if shown.dependOnMe.isEmpty {
                    NothingDepends(
                        state: state, search: search, zone: moment.zone,
                        hasOthers: !shown.working.isEmpty || !shown.toFinish.isEmpty || !shown.idle.isEmpty
                    )
                    .id("h:none")
                }
                NowRows(
                    shown: shown, openTexts: shown.dependOnMe.map { $0.openText(among: state.data.sessions) },
                    moment: moment, isSearching: !search.isEmpty, selected: selected, look: look)
            }
        }
    }
}

/// Is drawn again only when something in it is another one, and then only the rows that are.
private struct NowRows: View, Equatable {
    let shown: NowList
    /// Of the cards.
    let openTexts: [String]
    let moment: Moment
    let isSearching: Bool
    let selected: String?
    let look: BoardLook

    nonisolated static func == (one: Self, other: Self) -> Bool {
        one.shown == other.shown && one.openTexts == other.openTexts && one.moment == other.moment
            && one.isSearching == other.isSearching && one.selected == other.selected && one.look === other.look
    }

    var body: some View {
        let _ = drawn("list")
        if !shown.dependOnMe.isEmpty {
            SectionTitle(counted(shown.dependOnMe.count, "depends on you", "depend on you"), isLarge: true)
                .id("h:mine")
            ForEach(Array(zip(shown.dependOnMe, openTexts)), id: \.0.rowId) { session, openText in
                SessionCard(
                    session: session, openText: openText, moment: moment, isSelected: session.id == selected)
            }
        }
        if !shown.working.isEmpty {
            SectionTitle("Working and waiting: \(shown.working.count)").id("h:working")
            ForEach(shown.working, id: \.rowId) { session in
                ShortRow(
                    session: session, text: session.workingText(moment),
                    spoken: session.progressAtWork?.spoken(moment), isSelected: session.id == selected)
            }
        }
        if !shown.toFinish.isEmpty {
            SectionTitle("Left to finish: \(shown.toFinish.count)").id("h:finish")
            ForEach(shown.toFinish, id: \.rowId) { session in
                ShortRow(session: session, text: session.finishText(moment), isSelected: session.id == selected)
            }
        }
        if !shown.idle.isEmpty {
            // What was searched for is not hidden.
            let isUnfolded = look.showsIdle || isSearching
            IdleTitle(count: shown.idle.count, isUnfolded: isUnfolded, canFold: !isSearching) {
                look.showsIdle.toggle()
            }
            .id("h:idle")
            if isUnfolded {
                ForEach(shown.idle, id: \.rowId) { session in
                    ShortRow(session: session, text: session.idleText(moment), isSelected: session.id == selected)
                }
            }
        }
    }
}

extension Session {
    /// Its ID can be any text, so also that of a heading.
    fileprivate var rowId: String { "s:" + id }
}

struct SectionTitle: View {
    let text: String
    var isLarge = false
    /// When the text is not one to read aloud.
    var spoken: String?

    init(_ text: String, isLarge: Bool = false, spoken: String? = nil) {
        self.text = text
        self.isLarge = isLarge
        self.spoken = spoken
    }

    var body: some View {
        Text(text)
            .font(isLarge ? .title2.bold() : .headline)
            .accessibilityLabel(spoken ?? text)
            .accessibilityAddTraits(.isHeader)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.top, 16)
            .padding(.bottom, 8)
    }
}

/// Why a list is empty, at its top.
struct EmptyList: View {
    let title: String
    var texts: [String] = []

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title)
                .font(.title3.bold())
                .accessibilityAddTraits(.isHeader)
            ForEach(texts, id: \.self) { Text($0).font(.subheadline).foregroundStyle(.secondary) }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(16)
    }
}

/// Said only when it is so: with an old copy, "nothing" would be a guess.
private struct NothingDepends: View {
    let state: BoardState
    let search: SessionSearch
    let zone: TimeZone
    let hasOthers: Bool
    @Environment(\.fixedNow) private var fixedNow

    var body: some View {
        if !search.isEmpty {
            EmptyList(
                title: hasOthers
                    ? "None that depends on you has “\(search.text)”" : "No session has “\(search.text)”",
                texts: hasOthers
                    ? [] : ["Searched in the sessions of Now. The merged and ended ones are in Views."])
        } else if !state.isLive {
            let at = Texts.moment(state.dataAt, now: fixedNow ?? .now, in: zone)
            EmptyList(title: "Nothing depended on you at \(at). It may be different now.")
        } else {
            EmptyList(
                title: "Nothing depends on you",
                texts: hasOthers ? [] : ["No session is open, or all of them are archived."])
        }
    }
}

private struct SessionCard: View, Equatable {
    let session: Session
    let openText: String
    let moment: Moment
    let isSelected: Bool

    var body: some View {
        let _ = drawn("card")
        VStack(alignment: .leading, spacing: 0) {
            SessionButton(session: session, isSelected: isSelected) { about.padding(16) }
            buttons
        }
        .background(Color(.secondarySystemBackground))
        .clipShape(.rect(cornerRadius: 14))
        .padding(.horizontal, 12)
        .padding(.vertical, 5)
    }

    private var about: some View {
        VStack(alignment: .leading, spacing: 6) {
            Flow {
                StatusBadge(session: session)
                if let after = session.statusAfterWork { AfterWorkBadge(status: after) }
                AttentionBadges(session: session)
                if let since = moment.since(session.waitsSince).nonEmpty { Text(since).quiet() }
            }
            Text(session.shownTitle).font(.headline).atMost(3)
            if let why = session.cardText(moment).nonEmpty { Text(why).font(.subheadline).atMost(4) }
            if !session.answers.isEmpty { Text(session.answers.joined(separator: " · ")).quiet(lines: 3) }
            if !session.project.isEmpty || !session.machine.isEmpty {
                Flow {
                    FieldPill(.project, session.project)
                    FieldPill(.machine, session.machine)
                }
            }
        }
    }

    /// Where the answer is given: the session's own page for a question, the pull request for its trouble.
    @ViewBuilder
    private var buttons: some View {
        let page = session.status.kind == .needsYou || session.isStuck ? session.open.web : ""
        let pull = mayOpen(.pullRequest, session.status.pull) ? session.status.pull : ""
        if !page.isEmpty || !pull.isEmpty {
            Flow(spacing: 8, lineSpacing: 8) {
                if !page.isEmpty { LinkButton(openText, .web, page) }
                if !pull.isEmpty { LinkButton("Open #\(session.status.pullNumber)", .pullRequest, pull) }
            }
            .padding([.horizontal, .bottom], 16)
        }
    }
}

struct LinkButton: View {
    let text: String
    let kind: LinkKind
    let link: String
    @Environment(\.parts) private var parts

    init(_ text: String, _ kind: LinkKind, _ link: String) {
        self.text = text
        self.kind = kind
        self.link = link
    }

    var body: some View {
        Button(text) { parts?.links.open(kind, link) }
            .buttonStyle(.bordered)
            .accessibilityAddTraits(.isLink)
    }
}

private struct ShortRow: View, Equatable {
    let session: Session
    let text: String
    /// When the text is not one to read aloud.
    var spoken: String?
    let isSelected: Bool

    var body: some View {
        let _ = drawn("short row")
        SessionButton(session: session, isSelected: isSelected) {
            HStack(spacing: 12) {
                Dot(Tone(session).mark, isSquare: session.isStatusItsOwn)
                VStack(alignment: .leading, spacing: 2) {
                    Text(session.shownTitle).atMost(2)
                    if !text.isEmpty { Text(text).quiet(lines: 2).accessibilityLabel(spoken ?? text) }
                    if let after = session.statusAfterWork { AfterWorkBadge(status: after) }
                }
            }
            .frame(minHeight: 40)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
        }
    }
}

private struct IdleTitle: View {
    let count: Int
    let isUnfolded: Bool
    let canFold: Bool
    let fold: () -> Void

    var body: some View {
        VStack(spacing: 0) {
            Divider().padding(.top, 8)
            FoldRow(isUnfolded: isUnfolded, fold: fold) { Text("Idle: \(count)").font(.headline) }
                .disabled(!canFold)
        }
    }
}

/// A heading that folds what is under it.
struct FoldRow<Content: View>: View {
    let isUnfolded: Bool
    let fold: () -> Void
    @ViewBuilder var content: Content

    var body: some View {
        Button(action: fold) {
            HStack(spacing: 8) {
                Image(systemName: "chevron.right")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(.secondary)
                    .rotationEffect(.degrees(isUnfolded ? 90 : 0))
                    .accessibilityHidden(true)
                content
            }
            .frame(maxWidth: .infinity, minHeight: 28, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
            .contentShape(.rect)
        }
        .buttonStyle(Tappable())
        .accessibilityAddTraits(.isHeader)
        .accessibilityValue(isUnfolded ? "Unfolded" : "Folded")
        .accessibilityHint(isUnfolded ? "Folds it" : "Unfolds it")
    }
}
