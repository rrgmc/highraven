import Board
import Meaning
import SwiftUI

/// What the menu of a session opened, over the board.
struct MenuSheet: View {
    let page: MenuPage
    let parts: BoardParts
    /// The pill that is changed.
    @State private var path: [PillOwner]
    @State private var isSaving = false

    init(page: MenuPage, parts: BoardParts, pill: PillOwner? = nil) {
        self.page = page
        self.parts = parts
        _path = State(initialValue: pill.map { [$0] } ?? [])
    }

    var body: some View {
        let state = parts.board.state
        NavigationStack(path: $path) {
            Group {
                switch page.kind {
                case .categories: categories(state)
                case .note: note(state)
                case .title: title(state)
                case .pills: PillsPage(owners: page.session.pillOwners, state: state)
                }
            }
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Close") { parts.menu.close(page) } }
            }
            .navigationDestination(for: PillOwner.self) { owner in
                PillPage(owner: owner, state: state, isSaving: isSaving) { await save($0) }
            }
        }
        .environment(\.pillLooks, state.data.looks ?? PillLooks())
        .presentationDetents(page.kind == .pills ? [.large] : [.medium, .large])
        // How it ends shows on the page, and there is a limit to how long that takes.
        .interactiveDismissDisabled(isSaving)
        // Another collector has other categories and looks.
        .onChange(of: parts.menu.isHere(page)) { _, isHere in if !isHere { parts.menu.close(page) } }
    }

    @ViewBuilder
    private func categories(_ state: BoardState) -> some View {
        if let session = parts.menu.session(of: page) {
            CategoryPage(
                session: session, categories: state.data.categories, offer: MenuOffer(state),
                underWay: parts.marks.underWay(session.id)
            ) { chosen in
                // The one that it has already is no change.
                if chosen != session.category.chosen { parts.marks.change(session, .setCategory(chosen)) }
                parts.menu.close(page)
            }
        } else {
            // It was archived elsewhere meanwhile, or the collector does not know it any more.
            Color.clear.onAppear { parts.menu.close(page) }
        }
    }

    @ViewBuilder
    private func note(_ state: BoardState) -> some View {
        if let session = parts.menu.session(of: page) {
            NotePage(
                session: session, before: page.session.attention?.note ?? "", attention: state.data.attention,
                offer: MenuOffer(state), underWay: parts.marks.underWay(session.id)
            ) {
                parts.marks.change(session, $0)
                parts.menu.close(page)
            }
        } else {
            Color.clear.onAppear { parts.menu.close(page) }
        }
    }

    @ViewBuilder
    private func title(_ state: BoardState) -> some View {
        if let session = parts.menu.session(of: page) {
            TitlePage(
                session: session, before: page.session.title, offer: MenuOffer(state),
                underWay: parts.marks.underWay(session.id)
            ) {
                parts.marks.change(session, .setTitle($0.text))
                parts.menu.close(page)
            }
        } else {
            Color.clear.onAppear { parts.menu.close(page) }
        }
    }

    /// Nil when it is made.
    private func save(_ chosen: ChosenLook) async -> String? {
        isSaving = true
        let answer = await parts.board.setLook(chosen, of: page.collector)
        isSaving = false
        let trouble = answer.trouble(parts.board.state.collector?.name ?? "The collector")
        if parts.menu.page?.id != page.id {
            // A tap on a notice has closed it meanwhile.
            if let trouble { parts.say(trouble) }
        } else if trouble == nil {
            path = []
        }
        return trouble
    }
}

/// As on the desktop: what was put there by hand is chosen, else the project's default.
private struct CategoryPage: View {
    let session: Session
    let categories: Categories
    let offer: MenuOffer
    let underWay: SessionChange?
    let choose: (Int?) -> Void

    var body: some View {
        let chosen = session.category.chosen
        Form {
            if let why = offer.whyNot(underWay: underWay) { Section { Text(why).foregroundStyle(.secondary) } }
            Section {
                ForEach(categories.categories, id: \.id) { category in
                    ChoiceRow(category.name, isChosen: chosen == category.id, dot: RGB(text: category.color)) {
                        choose(category.id)
                    }
                }
                ChoiceRow(Texts.uncategorized, isChosen: chosen == 0) { choose(0) }
            } header: {
                Text(session.shownTitle).textCase(nil).atMost(2)
            }
            .disabled(!offer.canChange(underWay: underWay))
            Section {
                ChoiceRow("The project’s default", more: defaultText, isChosen: chosen == nil) { choose(nil) }
            } footer: {
                Text("For this session alone. A project’s default is chosen on a computer.")
            }
            .disabled(!offer.canChange(underWay: underWay))
        }
        .navigationTitle("Category of this session")
    }

    private var defaultText: String {
        let name = categories.defaultName(for: session.project)
        return session.project.isEmpty ? name : "\(PillField.project.shortName(of: session.project)): \(name)"
    }
}

/// One of several, with a tick at the one that is so.
private struct ChoiceRow: View {
    let text: String
    let more: String?
    let isChosen: Bool
    let dot: RGB?
    let choose: () -> Void
    @Environment(\.isEnabled) private var isEnabled

    init(_ text: String, more: String? = nil, isChosen: Bool, dot: RGB? = nil, choose: @escaping () -> Void) {
        self.text = text
        self.more = more
        self.isChosen = isChosen
        self.dot = dot
        self.choose = choose
    }

    var body: some View {
        Button(action: choose) {
            HStack(spacing: 10) {
                if let dot { Dot(Color(dot)) }
                VStack(alignment: .leading, spacing: 2) {
                    Text(text).foregroundStyle(isEnabled ? .primary : .secondary)
                    if let more { Text(more).quiet(lines: nil) }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                if isChosen {
                    Image(systemName: "checkmark")
                        .fontWeight(.semibold)
                        .foregroundStyle(isEnabled ? Color.accentColor : .secondary)
                        .accessibilityHidden(true)
                }
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isChosen ? .isSelected : [])
    }
}

/// The pills of one session, each as it looks now.
private struct PillsPage: View {
    let owners: [PillOwner]
    let state: BoardState

    var body: some View {
        Form {
            Section {
                ForEach(owners, id: \.self) { owner in
                    NavigationLink(value: owner) {
                        VStack(alignment: .leading, spacing: 6) {
                            Text(owner.text).accessibilityLabel(owner.spoken)
                            FieldPill(owner.field, owner.name).accessibilityHidden(true)
                        }
                        .padding(.vertical, 2)
                    }
                }
            } footer: {
                Text("A pill can have another icon, and a short text or none.")
            }
        }
        .navigationTitle("Customize Pills")
    }
}
