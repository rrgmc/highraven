import Board
import Meaning
import SwiftUI

// A title of my own for a session, which only High Raven shows (docs/design.md, "Renaming a session").

/// That a title is mine.
struct RenamedIcon: View {
    var body: some View { IconPicture(OwnIcon.edit.drawn, .secondary, size: 14) }
}

/// In the menu of a session. Nothing with a collector that cannot rename one.
struct TitleItems: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        if offer.canRename {
            Button {
                parts.menu.open(.title, for: session)
            } label: {
                Label("Rename…", systemImage: "pencil")
                Text("Only High Raven shows the new title.")
            }
            if session.isRenamed {
                Button {
                    parts.marks.change(session, .setTitle(nil))
                } label: {
                    Label("Restore Original Title", systemImage: "arrow.uturn.backward")
                    Text(session.shownOriginalTitle)
                }
            }
        }
    }
}

/// The same as actions of VoiceOver on a row.
struct TitleActions: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        if offer.canRename {
            Button("Rename…") { parts.menu.open(.title, for: session) }
            if session.isRenamed {
                Button("Restore Original Title") { parts.marks.change(session, .setTitle(nil)) }
            }
        }
    }
}

/// An empty title is the agent's own.
struct TitlePage: View {
    let session: Session
    let before: String
    let offer: MenuOffer
    let underWay: SessionChange?
    let save: (NewTitle) -> Void
    @State private var typed: String
    @FocusState private var isTyping: Bool

    init(
        session: Session, before: String, offer: MenuOffer, underWay: SessionChange?,
        save: @escaping (NewTitle) -> Void
    ) {
        self.session = session
        self.before = before
        self.offer = offer
        self.underWay = underWay
        self.save = save
        _typed = State(initialValue: before)
    }

    var body: some View {
        let new = offer.canChange(underWay: underWay) ? session.newTitle(before: before, typed: typed) : nil
        Form {
            if let why = offer.whyNot(underWay: underWay) { Section { Text(why).foregroundStyle(.secondary) } }
            Section {
                HStack {
                    // What an empty field gives.
                    TextField(session.isRenamed ? session.shownOriginalTitle : session.shownTitle, text: $typed)
                        .focused($isTyping)
                        .submitLabel(.done)
                        .onSubmit { if let new { save(new) } }
                        .accessibilityLabel("Title")
                    if !typed.isEmpty {
                        Button("Clear the title", systemImage: "xmark.circle.fill") { typed = "" }
                            .labelStyle(.iconOnly)
                            .buttonStyle(.borderless)
                            .foregroundStyle(.secondary)
                    }
                }
            } footer: {
                VStack(alignment: .leading, spacing: 8) {
                    Text("\(typed.unicodeScalars.count) of \(NewTitle.most) characters.")
                    if session.isRenamed { Text("Original title: \(session.shownOriginalTitle)") }
                    Text(
                        "Only High Raven shows this title. Its agent keeps its own, which comes back when you leave this empty."
                    )
                }
            }
        }
        .navigationTitle("Rename the session")
        .toolbar {
            ToolbarItem(placement: .confirmationAction) {
                Button("Save") { if let new { save(new) } }.disabled(new == nil)
            }
        }
        .onChange(of: typed) {
            let fitting = NewTitle.fitting(typed)
            if fitting != typed { typed = fitting }
        }
        .onAppear { isTyping = true }
    }
}
