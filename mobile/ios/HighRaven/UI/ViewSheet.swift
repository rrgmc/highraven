import Board
import Meaning
import SwiftUI

/// The pages about my views, over the board: a new one, another name, and the form.
struct ViewSheet: View {
    let page: ViewPage
    let parts: BoardParts

    var body: some View {
        NavigationStack {
            Group {
                switch page.kind {
                case .add: AddPage(views: parts.views.views, desk: parts.viewDesk)
                case .rename(let id):
                    if let view = parts.views.views[id] { RenamePage(view: view, desk: parts.viewDesk) }
                case .form(let id):
                    if let view = parts.views.views[id], let type = view.knownType { form(type, view) }
                }
            }
            .navigationBarTitleDisplayMode(.inline)
        }
        .presentationDetents(isForm ? [.large] : [.medium, .large])
    }

    private var isForm: Bool { if case .form = page.kind { true } else { false } }

    private func form(_ type: ViewType, _ view: SavedView) -> some View {
        type.form(ShownView(state: parts.board.state, view: view, parts: parts))
            .navigationTitle(type.formTitle)
            .toolbar {
                ToolbarItem(placement: .principal) { BarTitle(title: type.formTitle, below: view.shownName) }
                ToolbarItem(placement: .confirmationAction) { Button("Done", action: parts.viewDesk.close) }
            }
    }
}

/// Its type first, once there is more than one, and its name, which is the type's until one writes another.
private struct AddPage: View {
    let views: SavedViews
    let desk: ViewDesk
    @State private var type = ViewType.allCases[0]
    @State private var written: String?

    var body: some View {
        let name = written ?? views.freeName(type.label)
        NamePage(
            title: "Add a view", yes: "Add", name: Binding(get: { name }, set: { if $0 != name { written = $0 } }),
            desk: desk
        ) {
            desk.add(type.rawValue, name: name, settings: type.newSettings)
        } before: {
            if ViewType.allCases.count > 1 {
                Picker("Type", selection: $type) {
                    ForEach(ViewType.allCases) { type in
                        VStack(alignment: .leading, spacing: 2) {
                            Text(type.label)
                            Text(type.about).quiet(lines: nil)
                        }
                    }
                }
                .pickerStyle(.inline)
                .labelsHidden()
            }
        }
    }
}

private struct RenamePage: View {
    let view: SavedView
    let desk: ViewDesk
    @State private var name: String
    @FocusState private var isWriting: Bool

    init(view: SavedView, desk: ViewDesk) {
        self.view = view
        self.desk = desk
        _name = State(initialValue: view.shownName)
    }

    var body: some View {
        NamePage(title: "Rename the view", yes: "Rename", name: $name, desk: desk) {
            desk.rename(view.id, to: name)
        } before: {
        }
        .focused($isWriting)
        .onAppear { isWriting = true }
    }
}

/// A name, which cannot be empty.
private struct NamePage<Before: View>: View {
    let title: String
    let yes: String
    @Binding var name: String
    let desk: ViewDesk
    let done: () -> Void
    @ViewBuilder var before: Before

    var body: some View {
        let isEmpty = name.allSatisfy(\.isWhitespace)
        Form {
            before
            Section("Name") {
                HStack {
                    TextField("Name", text: $name)
                        .submitLabel(.done)
                        .onSubmit { if !isEmpty { done() } }
                    if !name.isEmpty {
                        Button("Clear the name", systemImage: "xmark.circle.fill") { name = "" }
                            .labelStyle(.iconOnly)
                            .buttonStyle(.plain)
                            .foregroundStyle(.secondary)
                    }
                }
            }
        }
        .navigationTitle(title)
        .toolbar {
            ToolbarItem(placement: .cancellationAction) { Button("Cancel", action: desk.close) }
            ToolbarItem(placement: .confirmationAction) { Button(yes, action: done).disabled(isEmpty) }
        }
    }
}

/// What my views need around the board, for both layouts: their pages, and the question before one is
/// deleted.
struct ViewPages: ViewModifier {
    let parts: BoardParts

    func body(content: Content) -> some View {
        let desk = parts.viewDesk
        content
            .sheet(
                item: Binding {
                    desk.page
                } set: {
                    if $0 == nil { desk.close() }
                }, onDismiss: desk.pageClosed
            ) {
                ViewSheet(page: $0, parts: parts)
            }
            .alert(
                "Delete “\(desk.leaving?.shownName ?? "")”?",
                isPresented: Binding(get: { desk.leaving != nil }, set: { if !$0 { desk.keep() } }),
                presenting: desk.leaving
            ) { _ in
                Button("Delete", role: .destructive) { withAnimation { desk.deleteLeaving() } }
                Button("Cancel", role: .cancel, action: desk.keep)
            } message: { _ in
                Text("Its filter, groups and order go with it. No session is deleted.")
            }
    }
}
