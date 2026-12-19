import SwiftUI

/// One plain screen: buttons, the sessions and a log. It answers questions, and is no start of an app.
@main
struct ProbeApp: App {
    @StateObject private var model = Model()
    @Environment(\.scenePhase) private var phase

    var body: some Scene {
        WindowGroup {
            Screen(model: model, log: .shared)
                .onOpenURL { model.take($0) }
                .onChange(of: phase) { _, new in model.phaseChanged(new) }
        }
    }
}

struct Screen: View {
    @ObservedObject var model: Model
    @ObservedObject var log: ProbeLog
    @State private var line = ""
    @State private var claudeId = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                TextField("Setup line", text: $line)
                    .textFieldStyle(.roundedBorder)
                    .textInputAutocapitalization(.never)
                    .autocorrectionDisabled()
                Button("Save setup") {
                    model.save(line)
                    line = ""
                }
            }
            if let setup = model.setup {
                Picker("Address", selection: $model.chosen) {
                    ForEach(Array(setup.hosts.enumerated()), id: \.offset) { number, host in
                        Text("\(host.label): \(host.name)").tag(number)
                    }
                }
            }
            HStack {
                Button("1 Key check") { model.checkKey(all: false) }
                Button("1 Key check, all") { model.checkKey(all: true) }
                Button("2 App settings") { model.openSettings() }
            }
            HStack {
                Button(model.isStreaming ? "3 Stop stream" : "3 Start stream") {
                    if model.isStreaming { model.stopStream() } else { model.startStream() }
                }
                Toggle("Keep in background", isOn: $model.keepsInBackground)
            }
            HStack {
                Button("5 Measure opening") { model.openAndMeasure(now(), "the tap") }
                Toggle("Measure at start", isOn: $model.atStart)
            }
            HStack {
                TextField("Remote Control ID or address", text: $claudeId)
                    .textFieldStyle(.roundedBorder)
                    .textInputAutocapitalization(.never)
                    .autocorrectionDisabled()
                Button("6 Open in Claude") { model.openInClaude(claudeId) }
            }
            HStack {
                ShareLink("Share log", item: log.file)
                Button("Copy log") {
                    UIPasteboard.general.string = try? String(contentsOf: log.file, encoding: .utf8)
                }
                Button("Clear log") { log.clear() }
            }
            List(model.rows) { Text($0.text).font(.caption).lineLimit(2) }
                .listStyle(.plain)
            ScrollViewReader { scroll in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        ForEach(Array(log.lines.enumerated()), id: \.offset) { number, line in
                            Text(line).id(number)
                        }
                    }
                    .font(.system(size: 11, design: .monospaced))
                    .textSelection(.enabled)
                }
                .onChange(of: log.lines.count) { _, count in scroll.scrollTo(count - 1, anchor: .bottom) }
            }
        }
        .buttonStyle(.bordered)
        .font(.callout)
        .padding()
    }
}
