import Board
import Meaning
import SwiftUI
import UIKit

// The menu of a session: what a viewer may change of it (docs/mobile.md, "A session").

extension EnvironmentValues {
    /// What the menus offer now. Nothing where sessions only show.
    @Entry var menuOffer = MenuOffer()
}

/// Its lines, in the menu of a long press and in that of the details.
struct SessionMenuItems: View {
    let session: Session
    let parts: BoardParts
    /// Only the lists hide a session: here that would hide what I am looking at.
    var isInDetails = false
    @Environment(\.menuOffer) private var offer

    var body: some View {
        let underWay = parts.marks.underWay(session.id)
        Section {
            Group {
                if let change = session.asideChange {
                    Button {
                        parts.marks.change(session, change)
                    } label: {
                        Label(session.asideText, systemImage: session.isSetAside ? "arrow.uturn.backward" : "clock")
                        Text(
                            session.isSetAside
                                ? "It counts again as one that needs you."
                                : "For later: it no longer counts as one that needs you, until it asks something new.")
                    }
                }
                AttentionItems(session: session, parts: parts)
                if !isInDetails || session.isArchived {
                    Button {
                        parts.marks.change(session, .archive(!session.isArchived))
                    } label: {
                        Label(session.archiveText, systemImage: session.isArchived ? "eye" : "eye.slash")
                        if !session.isArchived {
                            Text("It leaves the views until something new happens in it. Nothing changes in its agent's app.")
                        }
                    }
                }
                TitleItems(session: session, parts: parts)
                Button {
                    parts.menu.open(.categories, for: session)
                } label: {
                    Label("Category…", systemImage: "tag")
                    Text(session.categoryText)
                }
            }
            .disabled(!offer.canChange(underWay: underWay))
            if offer.hasPills(session) {
                Button("Customize Pills…", systemImage: "paintpalette") { parts.menu.open(.pills, for: session) }
                    .disabled(!offer.isLive)
            }
        } header: {
            if let why = offer.whyNot(underWay: underWay) { Text(why) }
        }
    }
}

extension Session {
    fileprivate var archiveText: String { isArchived ? "Unhide" : "Hide" }

    fileprivate var asideText: String { isSetAside ? "Take Back" : "Set Aside" }

    /// Nil for one that does not need me.
    var asideChange: SessionChange? {
        if isSetAside { return .setAside(nil) }
        return canBeSetAside ? .setAside(wait) : nil
    }
}

/// Gives a card or a row the menu, by a long press and as actions of VoiceOver.
struct WithSessionMenu: ViewModifier {
    let session: Session
    @Environment(\.parts) private var parts
    @Environment(\.menuOffer) private var offer

    func body(content: Content) -> some View {
        if let parts {
            content
                .contextMenu { SessionMenuItems(session: session, parts: parts) }
                .accessibilityActions {
                    if offer.isLive {
                        if let change = session.asideChange {
                            Button(session.asideText) { parts.marks.change(session, change) }
                        }
                        AttentionActions(session: session, parts: parts)
                        Button(session.archiveText) { parts.marks.change(session, .archive(!session.isArchived)) }
                        TitleActions(session: session, parts: parts)
                        Button("Category…") { parts.menu.open(.categories, for: session) }
                        if offer.hasPills(session) {
                            Button("Customize Pills…") { parts.menu.open(.pills, for: session) }
                        }
                    }
                }
        } else {
            content
        }
    }
}

/// In the bar of the details.
struct SessionMenuButton: View {
    let session: Session
    let parts: BoardParts

    var body: some View {
        Menu("Change the session", systemImage: "ellipsis.circle") {
            SessionMenuItems(session: session, parts: parts, isInDetails: true)
        }
    }
}

/// Shows only while a change is on its way: until then the session is as it was.
struct ChangeUnderWay: View {
    let sessionId: String
    @Environment(\.parts) private var parts

    var body: some View {
        if let change = parts?.marks.underWay(sessionId) {
            HStack(spacing: 8) {
                ProgressView().controlSize(.mini).accessibilityHidden(true)
                Text(change.underWayText).quiet()
            }
        }
    }
}

/// At the top of the details of an archived session.
struct ArchivedNote: View {
    let session: Session
    let parts: BoardParts
    @Environment(\.menuOffer) private var offer

    var body: some View {
        Flow(spacing: 12, lineSpacing: 8) {
            Text("This session is hidden.").font(.callout)
            Button("Unhide") { parts.marks.change(session, .archive(false)) }
                .buttonStyle(.bordered)
                .disabled(!offer.canChange(underWay: parts.marks.underWay(session.id)))
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
        .background(Color(.secondarySystemBackground))
    }
}

/// What the menus of both layouts need around the board: what they offer, their pages, and the time for
/// which a message shows.
struct SessionMenus: ViewModifier {
    /// As long as Android shows a message with a button.
    private static let messageTime = Duration.seconds(10)

    let parts: BoardParts

    private struct Said: Hashable {
        var result: Int?
        var isCovered: Bool
    }

    func body(content: Content) -> some View {
        let result = parts.marks.state.result
        let page = parts.menu.page
        content
            .sheet(
                item: Binding {
                    page
                } set: {
                    if $0 == nil { parts.menu.close() }
                }
            ) {
                MenuSheet(page: $0, parts: parts)
            }
            .environment(\.menuOffer, MenuOffer(parts.board.state))
            // A menu cannot wait for its icons.
            .task(id: parts.board.state.data.attention) {
                if !parts.board.state.data.attention.isEmpty { await PillIcons.shared.read() }
            }
            .task(id: Said(result: result?.id, isCovered: page != nil)) {
                guard let result, page == nil else { return }
                AccessibilityNotification.Announcement(result.text(parts.board.state.data)).post()
                // With VoiceOver it takes longer to get to the button, so there it stays until it is closed.
                if UIAccessibility.isVoiceOverRunning { return }
                try? await Task.sleep(for: Self.messageTime)
                if !Task.isCancelled { parts.marks.said(result) }
            }
    }
}

extension View {
    /// How the last change ended, at the bottom of a page until it was read.
    /// Nothing without `parts`, where another page over this one says it.
    func saysChanges(_ parts: BoardParts?) -> some View {
        overlay(alignment: .bottom) { if let parts { ChangeMessage(parts: parts) } }
    }
}

private struct ChangeMessage: View {
    let parts: BoardParts

    var body: some View {
        let state = parts.board.state
        VStack {
            if let result = parts.marks.state.result {
                HStack(spacing: 12) {
                    Text(result.text(state.data))
                        .font(.subheadline)
                        .frame(maxWidth: .infinity, alignment: .leading)
                    if result.canUndo(on: state) {
                        Button("Undo") { parts.marks.undo(result) }.font(.subheadline.bold())
                    }
                    Button("Close", systemImage: "xmark") { parts.marks.said(result) }
                        .labelStyle(.iconOnly)
                        .font(.footnote.bold())
                        .foregroundStyle(.secondary)
                }
                .padding(.horizontal, 16)
                .frame(minHeight: 52)
                .padding(.vertical, 4)
                .background(.regularMaterial, in: .rect(cornerRadius: 14))
                .overlay { RoundedRectangle(cornerRadius: 14).strokeBorder(Color(.separator)) }
                .shadow(color: .black.opacity(0.15), radius: 8, y: 2)
                .frame(maxWidth: 480)
                .padding(12)
                .accessibilityElement(children: .contain)
                .transition(.opacity)
            }
        }
        .animation(.default, value: parts.marks.state.result)
    }
}
