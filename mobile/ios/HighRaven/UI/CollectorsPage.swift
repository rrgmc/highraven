import Board
import SwiftUI

struct CollectorsPage: View {
    let collectors: Collectors
    var show: (PairedCollector) -> Void = { _ in }
    var remove: (PairedCollector) -> Void = { _ in }
    var pair: () -> Void = {}
    var layouts: () -> Void = {}
    /// Whether browse has the details beside the list.
    var hasDetailsBeside = false
    var setDetailsBeside: (Bool) -> Void = { _ in }
    /// What the system says of the notifications. Nil until it has.
    var permission: NoticePermission?
    var notices: () -> Void = {}
    /// What the line of the updates says.
    var updates = ""
    var openUpdates: () -> Void = {}
    var licenses: () -> Void = {}
    @State private var leaving: PairedCollector?

    var body: some View {
        List {
            if !collectors.all.isEmpty {
                Section {
                    ForEach(collectors.all) { row(of: $0) }
                } footer: {
                    if collectors.all.count > 1 { Text("The one that is chosen shows in your views.") }
                }
            }
            Section {
                Button(collectors.all.isEmpty ? "Pair with a collector" : "Pair with another…", action: pair)
            }
            Section {
                MoreLine("Notifications", about: permission?.words ?? "", action: notices)
                MoreLine("Session layouts", about: "How the sessions look in your views", action: layouts)
            }
            Section {
                Picker(
                    "Session details", selection: Binding(get: { hasDetailsBeside }, set: { setDetailsBeside($0) })
                ) {
                    Text("Over the list").tag(false)
                    Text("Beside the list").tag(true)
                }
            } footer: {
                Text("In a wide window, as on an iPad. On the board they always open over the columns.")
            }
            Section {
                MoreLine("Updates", about: updates, action: openUpdates)
                MoreLine("Licenses", about: "Of High Raven and of what is in it", action: licenses)
            }
        }
        .navigationTitle("Collectors")
        .navigationBarTitleDisplayMode(.inline)
        .alert(
            "Remove \(leaving?.name ?? "")?",
            isPresented: Binding(get: { leaving != nil }, set: { if !$0 { leaving = nil } }), presenting: leaving
        ) { collector in
            Button("Remove", role: .destructive) { remove(collector) }
            Button("Cancel", role: .cancel) {}
        } message: { _ in
            Text(
                "This device forgets the collector and its sessions. The collector goes on, and you can pair again.")
        }
    }

    private func row(of collector: PairedCollector) -> some View {
        HStack {
            if collectors.all.count > 1 {
                let isShown = collector.fingerprint == collectors.shown?.fingerprint
                Button {
                    show(collector)
                } label: {
                    HStack(spacing: 12) {
                        Image(systemName: isShown ? "checkmark.circle.fill" : "circle")
                            .foregroundStyle(isShown ? AnyShapeStyle(.tint) : AnyShapeStyle(.secondary))
                            .imageScale(.large)
                        about(collector)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .contentShape(.rect)
                }
                .buttonStyle(.plain)
                .accessibilityElement(children: .combine)
                .accessibilityAddTraits(isShown ? .isSelected : [])
            } else {
                // With one there is nothing to choose.
                about(collector)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .accessibilityElement(children: .combine)
            }
            Button("Remove…", role: .destructive) { leaving = collector }
                .buttonStyle(.borderless)
                .accessibilityLabel("Remove \(collector.name)…")
        }
    }

    private func about(_ collector: PairedCollector) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(collector.name)
            Group {
                if collector.needsPairing {
                    Text("Has to be paired again").foregroundStyle(.red)
                } else {
                    Text(collector.addresses.first?.description ?? "").foregroundStyle(.secondary)
                }
            }
            .font(.subheadline)
        }
    }
}

/// A line of a list that leads to another page.
struct MoreLine: View {
    let title: String
    let about: String
    let action: () -> Void

    init(_ title: String, about: String, action: @escaping () -> Void) {
        self.title = title
        self.about = about
        self.action = action
    }

    var body: some View {
        Button(action: action) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(title)
                    Text(about)
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
                Spacer()
                Image(systemName: "chevron.forward")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(.tertiary)
                    .accessibilityHidden(true)
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
    }
}
