import Board
import Meaning
import SwiftUI

/// The session layouts of this device: the built-in ones, my own, and which one is the default.
struct LayoutsPage: View {
    let desk: LayoutDesk
    /// The ID of the one whose page is open.
    @State var opened: String?
    @State private var renaming: SessionLayout?
    @State var leaving: SessionLayout?
    @State private var resetting: SessionLayout?
    @State private var newName = ""

    var body: some View {
        let layouts = desk.layouts
        List {
            Section {
                Picker("Default layout", selection: Binding(get: { layouts.standard.id }, set: desk.setDefault)) {
                    ForEach(layouts.all) { Text($0.name).tag($0.id) }
                }
            } footer: {
                Text("New views follow it, and so do those that have chosen no other.")
            }
            Section("Built in") {
                ForEach(layouts.all.filter(\.isBuiltIn)) { line($0) }
            }
            Section("My layouts") {
                ForEach(layouts.own) { line($0) }
                Button("Add a layout", systemImage: "plus") { opened = desk.add(name: "New layout") }
            }
        }
        .navigationTitle("Session layouts")
        .navigationBarTitleDisplayMode(.inline)
        .navigationDestination(item: $opened) { id in
            LayoutPage(id: id, desk: desk, opened: $opened).id(id)
        }
        .alert(
            "Rename the layout", isPresented: Binding(get: { renaming != nil }, set: { if !$0 { renaming = nil } }),
            presenting: renaming
        ) { layout in
            TextField("Name", text: $newName)
            Button("Rename") { desk.rename(layout.id, to: newName) }
            Button("Cancel", role: .cancel) {}
        }
        .asksToDelete($leaving, desk)
        .asksToReset($resetting, desk)
    }

    private func line(_ layout: SessionLayout) -> some View {
        let isDefault = layout.id == desk.layouts.standard.id
        let uses = desk.uses(of: layout.id)
        return Button {
            opened = layout.id
        } label: {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(layout.name)
                    Text(
                        joined(
                            layout.purpose, uses == 0 ? "not used" : counted(uses, "view", "views"),
                            desk.layouts.isChanged(layout.id) ? "changed" : nil
                        ).capitalizedFirst
                    )
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                if isDefault { Text("Default").font(.subheadline).foregroundStyle(.secondary) }
                Image(systemName: "chevron.forward")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(.tertiary)
                    .accessibilityHidden(true)
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .contextMenu { commands(layout, isDefault: isDefault) }
        .swipeActions(allowsFullSwipe: false) {
            if !layout.isBuiltIn { Button("Delete", systemImage: "trash") { leaving = layout }.tint(.red) }
        }
        .accessibilityActions { commands(layout, isDefault: isDefault) }
    }

    @ViewBuilder
    private func commands(_ layout: SessionLayout, isDefault: Bool) -> some View {
        if !isDefault {
            Button("Make it the default", systemImage: "checkmark.circle") { desk.setDefault(layout.id) }
        }
        Button("Duplicate", systemImage: "plus.square.on.square") { opened = desk.duplicate(layout.id) }
        if !layout.isBuiltIn {
            Button("Rename…", systemImage: "pencil") {
                newName = layout.name
                renaming = layout
            }
            Button("Delete…", systemImage: "trash", role: .destructive) { leaving = layout }
        } else if desk.layouts.isChanged(layout.id) {
            Button("Reset…", systemImage: "arrow.uturn.backward") { resetting = layout }
        }
    }
}

extension View {
    /// Before a layout is deleted. `done` is after a yes.
    fileprivate func asksToDelete(
        _ leaving: Binding<SessionLayout?>, _ desk: LayoutDesk, done: @escaping () -> Void = {}
    ) -> some View {
        alert(
            "Delete “\(leaving.wrappedValue?.name ?? "")”?",
            isPresented: Binding(get: { leaving.wrappedValue != nil }, set: { if !$0 { leaving.wrappedValue = nil } }),
            presenting: leaving.wrappedValue
        ) { layout in
            Button("Delete", role: .destructive) {
                withAnimation { desk.delete(layout.id) }
                done()
            }
            Button("Cancel", role: .cancel) {}
        } message: { layout in
            Text(layout.leavingText(desk.uses(of: layout.id), isDefault: desk.layouts.standard.id == layout.id))
        }
    }
}

extension View {
    /// Before a built-in layout looks again as it came.
    fileprivate func asksToReset(_ resetting: Binding<SessionLayout?>, _ desk: LayoutDesk) -> some View {
        alert(
            "Reset “\(resetting.wrappedValue?.name ?? "")”?",
            isPresented: Binding(
                get: { resetting.wrappedValue != nil }, set: { if !$0 { resetting.wrappedValue = nil } }),
            presenting: resetting.wrappedValue
        ) { layout in
            Button("Reset", role: .destructive) { withAnimation { desk.reset(layout.id) } }
            Button("Cancel", role: .cancel) {}
        } message: { layout in
            Text("It looks again as it came. This cannot be undone. " + layout.useText(desk.uses(of: layout.id)))
        }
    }
}

/// One layout: its name, how the sessions look with it, and every choice. Each counts at once.
struct LayoutPage: View {
    /// Where the preview is.
    enum Place: Equatable {
        /// It stays at the top, and the choices scroll below it.
        case above
        /// In a wide window.
        case beside
        /// Where it would leave the choices no room: with large text, or on a phone held sideways.
        case inTheList

        /// Two columns, each at least as wide as a phone that is held upright.
        static let widthForTwo = 640.0

        init(width: Double, isLow: Bool, hasLargeText: Bool) {
            self = isLow || hasLargeText ? .inTheList : width >= Self.widthForTwo ? .beside : .above
        }
    }

    let id: String
    let desk: LayoutDesk
    /// The ID of this one. A copy takes its place, and nil leads back.
    @Binding var opened: String?
    /// As it is typed. It counts at the end, as half a name can be that of another layout.
    @State private var name: String?
    @State private var leaving: SessionLayout?
    @State private var resetting: SessionLayout?
    @FocusState private var isNaming: Bool
    @Environment(\.verticalSizeClass) private var heightClass
    @Environment(\.dynamicTypeSize) private var textSize

    var body: some View {
        GeometryReader { window in
            if let layout = desk.layouts[id] {
                let place = Place(
                    width: window.size.width, isLow: heightClass == .compact, hasLargeText: textSize.isAccessibilitySize
                )
                // The same form in each, so that it keeps its place when the device is turned.
                let both =
                    place == .beside
                    ? AnyLayout(HStackLayout(spacing: 0)) : AnyLayout(VStackLayout(spacing: 0))
                both {
                    if place != .inTheList {
                        VStack(alignment: .leading, spacing: 6) {
                            // As the heading of a section.
                            Text("Preview")
                                .font(.subheadline.weight(.semibold))
                                .foregroundStyle(.secondary)
                                .accessibilityAddTraits(.isHeader)
                                .padding(.horizontal, 16)
                            ScrollView { LayoutPreview(look: layout.look) }
                                .background(Color(.secondarySystemGroupedBackground))
                        }
                        .background(Color(.systemGroupedBackground))
                        .frame(
                            width: place == .beside ? window.size.width / 2 : nil,
                            height: place == .above ? window.size.height * 0.36 : nil)
                        Divider()
                    }
                    Form {
                        about(layout)
                        if place == .inTheList {
                            Section("Preview") { LayoutPreview(look: layout.look).listRowInsets(EdgeInsets()) }
                        }
                        LayoutChoices(
                            look: Binding(get: { desk.layouts[id]?.look ?? layout.look }, set: { desk.setLook(id, $0) })
                        )
                        commands(layout)
                    }
                }
                .navigationTitle(layout.name)
                .asksToDelete($leaving, desk) { opened = nil }
                .asksToReset($resetting, desk)
            }
        }
        // The name is at the top, and the preview keeps its height while it is typed.
        .ignoresSafeArea(.keyboard)
        .navigationBarTitleDisplayMode(.inline)
        .modifier(WideSheet())
        .onChange(of: isNaming) { if !isNaming { rename() } }
        .onDisappear(perform: rename)
    }

    private func rename() {
        if let name { desk.rename(id, to: name) }
        name = nil
    }

    @ViewBuilder
    private func about(_ layout: SessionLayout) -> some View {
        let use = layout.useText(desk.uses(of: id))
        if layout.isBuiltIn {
            Section {
                Text(joined(layout.purpose.map { $0 + "." }, "It is built in, so it keeps its name.", by: " "))
            } footer: {
                Text(use)
            }
        } else {
            Section {
                TextField("Name", text: Binding(get: { name ?? layout.name }, set: { name = $0 }))
                    .focused($isNaming)
                    .submitLabel(.done)
            } header: {
                Text("Name")
            } footer: {
                Text(use)
            }
        }
    }

    private func commands(_ layout: SessionLayout) -> some View {
        Section {
            makeDefault
            duplicate
            if !layout.isBuiltIn {
                Button("Delete…", role: .destructive) { leaving = layout }
            } else if desk.layouts.isChanged(layout.id) {
                Button("Reset…", role: .destructive) { resetting = layout }
            }
        }
    }

    @ViewBuilder
    private var makeDefault: some View {
        let isDefault = desk.layouts.standard.id == id
        Button(isDefault ? "This is the default" : "Make it the default") { desk.setDefault(id) }
            .disabled(isDefault)
    }

    private var duplicate: some View {
        Button("Duplicate") {
            rename()
            opened = desk.duplicate(id)
        }
    }
}

/// On a tablet, the sheet that this is in has room for two columns. Before iOS 18 every sheet has it.
private struct WideSheet: ViewModifier {
    func body(content: Content) -> some View {
        if #available(iOS 18, *) { content.presentationSizing(.page) } else { content }
    }
}

/// All that a layout offers here, in the groups of the desktop's window.
struct LayoutChoices: View {
    @Binding var look: SessionLook

    var body: some View {
        Section("Agent state and work status") {
            choice("Agent state", $look.state) { $0.title(symbol: "Colored circle") }
            choice("Work status", $look.status) { $0.title(symbol: "Colored square") }
        }
        Section {
            choice("Space", $look.spacing, \.title)
            Toggle("Highlight the last active one", isOn: $look.highlightsLatest)
            Toggle("Fade the highlight after 15 seconds", isOn: $look.highlightFades).disabled(!look.highlightsLatest)
            Toggle("Shade every other row", isOn: $look.stripes)
        } header: {
            Text("Rows")
        } footer: {
            Text("The highlight is for each group. A view sorted by last activity never shows it.")
        }
        Section("Pills") {
            choice("Project", $look.project, \.title)
            choice("Account", $look.account, \.accountTitle)
            choice("Agent", $look.agent, \.title)
            choice("Machine", $look.machine, \.title)
        }
        Section("Numbers") {
            choice("Context size", $look.context, \.title)
            Toggle("Show the last activity", isOn: $look.lastActivity)
        }
        Section("Work") {
            choice("Progress", $look.progress, \.title)
            Toggle("Show the summary", isOn: $look.summary)
        }
        Section {
            choice("Branches", $look.offeredRepositories, SessionLook.Repositories.offered, \.title)
            if let most = look.mostBranches {
                Stepper(value: $look.offeredMost, in: 1...SessionLook.mostOffered) {
                    LabeledContent("The most branches", value: "\(most)")
                }
                .accessibilityLabel("The most branches")
                .accessibilityValue("\(most)")
            }
            choice("Pull requests", $look.pulls, \.title)
            // They are beside their pull requests.
            choice("Checks", $look.checks, \.title).disabled(look.pulls == .hidden)
        } header: {
            Text("Branches and pull requests")
        } footer: {
            Text(
                "With “At most”, those with a problem come first, and the last line says how many more there are. "
                    + "A problem is a conflict, a request for changes, or a failed check.")
        }
    }

    private func choice<Value: Hashable & CaseIterable>(
        _ title: String, _ chosen: Binding<Value>, _ text: @escaping (Value) -> String
    ) -> some View where Value.AllCases == [Value] {
        choice(title, chosen, Value.allCases, text)
    }

    private func choice<Value: Hashable>(
        _ title: String, _ chosen: Binding<Value>, _ values: [Value], _ text: @escaping (Value) -> String
    ) -> some View {
        Picker(title, selection: chosen) {
            ForEach(values, id: \.self) { Text(text($0)) }
        }
    }
}

extension SessionLook.Repositories {
    /// Without `all`, which only the desktop offers.
    static let offered: [Self] = [.oneLine, .atMost, .hidden]
}

extension SessionLook {
    /// What comes nearest to a choice of the desktop. That one stays until another is made here.
    var offeredRepositories: Repositories {
        get { repositories == .all ? .atMost : repositories }
        set { repositories = newValue }
    }

    var offeredMost: Int {
        get { mostBranches ?? min(mostRepositories, Self.mostOffered) }
        set { (repositories, mostRepositories) = (.atMost, newValue) }
    }
}
