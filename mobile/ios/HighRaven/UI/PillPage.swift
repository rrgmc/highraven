import Board
import Meaning
import SwiftUI

/// Gives one project, machine or account another icon, and a short text or none (docs/pills.md).
struct PillPage: View {
    let state: BoardState
    let isSaving: Bool
    /// Gives what went wrong, or nil.
    let save: (ChosenLook) async -> String?
    // What is chosen here stays when the collector tells of another look meanwhile.
    @State private var form: PillForm
    @State private var trouble: String?
    @State private var isChoosing = false

    init(owner: PillOwner, state: BoardState, isSaving: Bool, save: @escaping (ChosenLook) async -> String?) {
        self.state = state
        self.isSaving = isSaving
        self.save = save
        let look = state.data.looks?.look(of: owner.field.rawValue, owner.name) ?? PillLook()
        _form = State(initialValue: PillForm(owner, look))
    }

    private var owner: PillOwner { form.owner }

    var body: some View {
        let offer = MenuOffer(state)
        Form {
            if let trouble = offer.whyNot(underWay: nil) ?? trouble {
                Section { Text(trouble).foregroundStyle(Tone.bad.mark) }
            }
            Section {
                FieldPill(owner.field, owner.name)
                    .environment(\.pillLooks, looks)
                    .frame(maxWidth: .infinity, alignment: .leading)
            } header: {
                VStack(alignment: .leading, spacing: 2) {
                    Text(owner.text).atMost(2)
                    if owner.shortName != owner.name { Text(owner.name).quiet(lines: 2) }
                }
                .textCase(nil)
            } footer: {
                Text(
                    "This look shows on every computer and phone that uses \(state.collector?.name ?? "the collector")."
                )
            }
            Section {
                Button {
                    isChoosing = true
                } label: {
                    IconLabel(owner: owner, icon: form.icon, image: looks.image(of: form.icon))
                }
                .buttonStyle(.plain)
                .accessibilityHint("Chooses an icon")
                if !form.icon.isEmpty { Button("Use the usual one") { form.icon = "" } }
            }
            Section("Shows") {
                Picker("Shows", selection: $form.shows) {
                    ForEach(PillLook.Shows.allCases, id: \.self) { Text($0.label) }
                }
                .pickerStyle(.inline)
                .labelsHidden()
                if form.shows == .text {
                    TextField("At most \(PillLook.mostText) characters", text: $form.text)
                        .submitLabel(.done)
                        .accessibilityLabel("Short text, at most \(PillLook.mostText) characters")
                }
            }
        }
        .disabled(isSaving)
        .navigationTitle("Customize Pill")
        .navigationBarBackButtonHidden(isSaving)
        .toolbar {
            ToolbarItem(placement: .confirmationAction) {
                if isSaving {
                    ProgressView().accessibilityLabel("Saving")
                } else {
                    Button("Save", action: start).disabled(!offer.isLive || !form.isComplete)
                }
            }
        }
        .navigationDestination(isPresented: $isChoosing) {
            IconPage(chosen: form.icon) {
                form.icon = $0
                isChoosing = false
            }
        }
    }

    /// With this one as it will be.
    private var looks: PillLooks {
        var looks = state.data.looks ?? PillLooks()  // which has the images
        looks.choose(form.chosen)
        return looks
    }

    private func start() {
        trouble = nil
        Task {
            trouble = await save(form.chosen)
            if let trouble { AccessibilityNotification.Announcement(trouble).post() }
        }
    }
}

private struct IconLabel: View {
    let owner: PillOwner
    let icon: String
    /// Of that icon, when it is one.
    let image: PillImage?

    var body: some View {
        let chosen = PillIcons.shared.icon(icon)
        let picture = PillIcons.shared.picture(image)
        HStack(spacing: 16) {
            if let picture {
                ImagePicture(picture, size: 24)
            } else if let chosen {
                OwnColorPicture(icon: chosen, size: 24)
            } else {
                IconPicture(owner.field.icon(of: owner.name), .primary, size: 24)
            }
            VStack(alignment: .leading, spacing: 2) {
                Text("Icon")
                // One that only a newer version has is kept.
                Text(
                    PillImage.isID(icon)
                        ? "An image, chosen on a computer" : chosen?.icon.title ?? icon.nonEmpty ?? "The usual one"
                )
                .quiet(lines: nil)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Image(systemName: "chevron.right")
                .font(.footnote.weight(.semibold))
                .foregroundStyle(.tertiary)
                .accessibilityHidden(true)
        }
        .contentShape(.rect)
        .accessibilityElement(children: .combine)
        .task(id: icon) { if !icon.isEmpty, picture == nil { await PillIcons.shared.read() } }
    }
}

/// On the ground of the screen, not of a pill.
private struct OwnColorPicture: View {
    let icon: PillIcons.Chosen
    let size: Double
    @Environment(\.colorScheme) private var scheme

    var body: some View {
        let (ink, ground) = scheme == .dark ? (RGB(0xFFFFFF), RGB(0x1C1C1E)) : (RGB(0), RGB(0xFFFFFF))
        IconPicture(icon.drawn, Color(icon.icon.color(ink: ink, ground: ground)), size: size)
    }
}

/// Every icon that there is, and a search for them.
struct IconPage: View {
    private struct Asked: Hashable {
        var search: String
        var isRead: Bool
    }

    let chosen: String
    let choose: (String) -> Void
    @State private var search = ""
    @State private var found: [LibraryIcon]?
    @ScaledMetric(relativeTo: .caption2) private var width = 80.0

    var body: some View {
        let library = PillIcons.shared.library
        ScrollViewReader { scroller in
            ScrollView {
                if let found, found.isEmpty {
                    EmptyList(title: "No icon has this name.")
                } else if let found {
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: width), alignment: .top)], spacing: 4) {
                        ForEach(found) { icon in cell(icon) }
                    }
                    .padding(8)
                } else {
                    ProgressView().padding(32)
                }
            }
            .onChange(of: found) {
                // Another search begins at its best ones.
                if let first = found?.first { scroller.scrollTo(first.id, anchor: .top) }
            }
        }
        .navigationTitle("Choose an Icon")
        .searchable(text: $search, placement: .navigationBarDrawer(displayMode: .always))
        .autocorrectionDisabled()
        .textInputAutocapitalization(.never)
        .task { await PillIcons.shared.read() }
        .task(id: Asked(search: search, isRead: library != nil)) {
            guard let library else { return }
            let icons = await Self.find(search, in: library)
            if !Task.isCancelled { found = icons }
        }
    }

    /// Away from the main thread, as there are thousands.
    @concurrent
    private nonisolated static func find(_ text: String, in library: IconLibrary) async -> [LibraryIcon] {
        library.search(text)
    }

    private func cell(_ icon: LibraryIcon) -> some View {
        let isChosen = icon.id == chosen
        return Button {
            choose(icon.id)
        } label: {
            VStack(spacing: 6) {
                if let picture = PillIcons.shared.icon(icon.id) { OwnColorPicture(icon: picture, size: 28) }
                Text(icon.title)
                    .font(.caption2)
                    .foregroundStyle(isChosen ? .primary : .secondary)
                    .multilineTextAlignment(.center)
                    .atMost(2)
            }
            .frame(maxWidth: .infinity)
            .padding(.horizontal, 4)
            .padding(.vertical, 10)
            .background(isChosen ? Color.accentColor.opacity(0.18) : .clear, in: .rect(cornerRadius: 10))
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .accessibilityLabel(icon.title)
        .accessibilityAddTraits(isChosen ? .isSelected : [])
    }
}
