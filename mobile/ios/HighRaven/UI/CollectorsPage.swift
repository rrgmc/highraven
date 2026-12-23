import Board
import SwiftUI

struct CollectorsPage: View {
    let collectors: Collectors
    var show: (PairedCollector) -> Void = { _ in }
    var remove: (PairedCollector) -> Void = { _ in }
    var pair: () -> Void = {}
    /// How the lists show the state and the status.
    var symbols: () -> Void = {}
    @State private var leaving: PairedCollector?

    var body: some View {
        List {
            if !collectors.all.isEmpty {
                Section {
                    ForEach(collectors.all) { row(of: $0) }
                } footer: {
                    if collectors.all.count > 1 { Text("The one that is chosen shows on Now and in Views.") }
                }
            }
            Section {
                Button(collectors.all.isEmpty ? "Pair with a collector" : "Pair with another…", action: pair)
            }
            Section {
                Button(action: symbols) {
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("State and status")
                            Text("As labels or as coloured symbols in the lists")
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
