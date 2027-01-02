import Board
import Meaning
import SwiftUI

// What I say of a session by hand: its level, with a note, and its switches (docs/protocol.md, "Attention").
// All that they are called and do comes from the collector.

extension EnvironmentValues {
    /// The levels and the switches that the shown collector has.
    @Entry var attention = AttentionChoices()
}

/// Of a level or a switch: a flag until the icons are read, and for one that only a newer version has.
struct ChoiceIcon: View {
    let id: String
    let size: Double

    init(_ id: String, size: Double = 14) {
        self.id = id
        self.size = size
    }

    var body: some View {
        IconPicture(PillIcons.shared.icon(id)?.drawn ?? OwnIcon.level.drawn, .secondary, size: size)
            .task(id: id) { if !id.isEmpty { await PillIcons.shared.read() } }
    }
}

extension Session {
    /// Whether it has something to show beside its title.
    var hasMarks: Bool { isRenamed || attention != nil || !switches.isEmpty }
}

/// In a row, after its title: a pencil when the title is mine, the level, unless it is the default one, and what is turned on. VoiceOver says
/// them in words, with the note.
struct AttentionIcons: View {
    let session: Session
    let moment: Moment
    @Environment(\.attention) private var choices

    var body: some View {
        if let renamed = session.renamedText { icon(RenamedIcon(), renamed) }
        if let attention = session.attention {
            icon(
                ChoiceIcon(choices.level(attention.level)?.icon ?? ""),
                "Attention: \(Texts.attention(choices, attention, now: moment.now))")
        }
        ForEach(session.switches, id: \.self) {
            icon(ChoiceIcon(choices.theSwitch($0)?.icon ?? ""), "Marked as \(Texts.switchName(choices, $0))")
        }
    }

    private func icon(_ icon: some View, _ spoken: String) -> some View {
        icon
            // At the middle of the letters of the title.
            .alignmentGuide(.firstTextBaseline) { $0[.bottom] - $0.height * 0.14 }
            .accessibilityElement()
            .accessibilityLabel(spoken)
    }
}

/// On the page of a session: the same in words. What each does is under "About".
struct AttentionLines: View {
    let session: Session
    let moment: Moment
    @Environment(\.attention) private var choices

    var body: some View {
        if session.hasMarks {
            Flow(spacing: 12) {
                if let renamed = session.renamedText { line(RenamedIcon(), renamed) }
                if let attention = session.attention {
                    line(ChoiceIcon(choices.level(attention.level)?.icon ?? ""), Texts.attention(choices, attention, now: moment.now))
                }
                ForEach(session.switches, id: \.self) {
                    line(ChoiceIcon(choices.theSwitch($0)?.icon ?? ""), Texts.switchName(choices, $0))
                }
            }
        }
    }

    private func line(_ icon: some View, _ text: String) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 4) {
            icon
                .alignmentGuide(.firstTextBaseline) { $0[.bottom] - $0.height * 0.14 }
            Text(text).quiet(lines: nil).textSelection(.enabled)
        }
    }
}

// MARK: In the menu

/// The levels in a menu of their own, and each switch as a command.
struct AttentionItems: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        if !offer.attention.levels.isEmpty {
            Menu {
                LevelItems(session: session, parts: parts)
            } label: {
                Label("Attention", systemImage: "flag")
                Text(Texts.level(offer.attention, session.level))
            }
        }
        ForEach(offer.switches(of: session)) { ChoiceItem(offered: $0, session: session, parts: parts) }
    }
}

/// The levels, with a tick at the one that the session has, and its note.
struct LevelItems: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        Section("How much this session may disturb you. Nothing is sent to its agent.") {
            ForEach(offer.levels(of: session)) { ChoiceItem(offered: $0, session: session, parts: parts) }
        }
        Section {
            Button {
                parts.menu.open(.note, for: session)
            } label: {
                Label("Note…", systemImage: "note.text")
                Text(session.attention?.note.nonEmpty ?? "One line on why, which shows in the session’s row.")
            }
            // The default level has none.
            .disabled(session.attention == nil)
        }
    }
}

/// With a tick when it is so, which VoiceOver says too.
private struct ChoiceItem: View {
    let offered: OfferedChoice
    let session: Session
    let parts: BoardParts

    var body: some View {
        let choice = offered.choice
        Toggle(
            isOn: Binding {
                offered.isChosen
            } set: { _ in
                if let change = offered.change { parts.marks.change(session, change) }
            }
        ) {
            Label {
                Text(choice.name)
            } icon: {
                (PillIcons.shared.icon(choice.icon)?.drawn ?? OwnIcon.level.drawn).menuImage
            }
            if !choice.about.isEmpty { Text(choice.about) }
        }
    }
}

/// The same as actions of VoiceOver on a row: only what would change something.
struct AttentionActions: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        ForEach(offer.levels(of: session)) { level in
            if let change = level.change {
                Button("Attention: \(level.choice.name)") { parts.marks.change(session, change) }
            }
        }
        if session.attention != nil, !offer.attention.levels.isEmpty {
            Button("Note…") { parts.menu.open(.note, for: session) }
        }
        ForEach(offer.switches(of: session)) { one in
            if let change = one.change {
                Button("\(one.isChosen ? "Turn off" : "Turn on") \(one.choice.name)") {
                    parts.marks.change(session, change)
                }
            }
        }
    }
}

// MARK: The note

/// One line on why the session has its level.
struct NotePage: View {
    let session: Session
    let attention: AttentionChoices
    let offer: MenuOffer
    let underWay: SessionChange?
    let save: (SessionChange) -> Void
    @State private var typed: String
    @FocusState private var isTyping: Bool

    init(
        session: Session, before: String, attention: AttentionChoices, offer: MenuOffer, underWay: SessionChange?,
        save: @escaping (SessionChange) -> Void
    ) {
        self.session = session
        self.attention = attention
        self.offer = offer
        self.underWay = underWay
        self.save = save
        _typed = State(initialValue: before)
    }

    var body: some View {
        let change = offer.canChange(underWay: underWay) ? session.noteChange(typed: typed) : nil
        Form {
            if let why = offer.whyNot(underWay: underWay) { Section { Text(why).foregroundStyle(.secondary) } }
            Section {
                TextField("Such as: waits for the design team", text: $typed)
                    .focused($isTyping)
                    .submitLabel(.done)
                    .onSubmit { if let change { save(change) } }
                    .accessibilityLabel("Note")
            } header: {
                Text(session.shownTitle).textCase(nil).atMost(2)
            } footer: {
                Text(footer)
            }
        }
        .navigationTitle("Note")
        .toolbar {
            ToolbarItem(placement: .confirmationAction) {
                Button("Save") { if let change { save(change) } }.disabled(change == nil)
            }
        }
        .onChange(of: typed) {
            let fitting = SessionAttention.fitting(typed)
            if fitting != typed { typed = fitting }
        }
        .onAppear { isTyping = true }
    }

    private var footer: String {
        if session.attention == nil { return "Its level has ended, and only a level has a note." }
        return "Why it has the level \(Texts.level(attention, session.level)). It shows in the session’s row. "
            + "\(typed.unicodeScalars.count) of \(SessionAttention.mostNote) characters."
    }
}
