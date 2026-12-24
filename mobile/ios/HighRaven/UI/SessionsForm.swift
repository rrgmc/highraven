import Board
import Meaning
import SwiftUI

/// The desktop's settings of a list of sessions, with its names, choices and defaults.
struct SessionsForm: View {
    let state: BoardState
    @Binding var settings: SessionListSettings
    var start = FormTab.filter(.state)
    @Environment(\.symbolLook) private var symbolLook
    @Environment(\.parts) private var parts

    var body: some View {
        FilterForm(state: state, filter: $settings.filter, ownTitle: "View", chosen: start) {
            groups
            order
            Section {
                symbol("State as", "Coloured circle", inAll: symbolLook.state, $settings.symbols.state)
                symbol("Status as", "Coloured square", inAll: symbolLook.status, $settings.symbols.status)
            }
            Section {
                Toggle("Show the step a session works on", isOn: $settings.tasks)
                Toggle("Show summaries", isOn: $settings.summaries)
                Toggle("Show repositories and branches", isOn: $settings.repositories)
                Toggle("Show pull requests and checks", isOn: $settings.pulls)
                Toggle("Show the context size", isOn: $settings.context)
                Toggle("Show the last activity", isOn: $settings.times)
            }
        } more: {
            Toggle("Show archived sessions", isOn: $settings.archived)
        }
        .safeAreaInset(edge: .bottom, spacing: 0) { WhatShows(state: state, settings: settings) }
        .task(id: settings.archived) {
            if settings.archived { await parts?.board.keepArchived() }
        }
    }

    /// A row for each level, and one more for the next.
    private var groups: some View {
        Section {
            ForEach(0..<settings.group.levelsOffered, id: \.self) { depth in
                Picker(depth == 0 ? "Group by" : "Level \(depth + 1) of the groups", selection: level(at: depth)) {
                    ForEach([nil] + settings.group.choices(at: depth), id: \.self) { level in
                        Text(GroupLevel.text(level, at: depth)).tag(level)
                    }
                }
            }
        }
    }

    private func level(at depth: Int) -> Binding<GroupLevel?> {
        Binding {
            settings.group.level(at: depth)
        } set: {
            settings.group = settings.group.with($0, at: depth)
        }
    }

    private var order: some View {
        Section {
            Picker("Sort by", selection: $settings.order) {
                ForEach(SessionOrder.allCases, id: \.self) { Text($0.title) }
            }
            if settings.order.canReverse {
                Picker("Direction", selection: $settings.reversed) {
                    ForEach([false, true], id: \.self) { Text(settings.order.direction(reversed: $0)) }
                }
            }
            Toggle("Needs input first", isOn: $settings.needsInputFirst)
        }
    }

    /// As in the whole app, as a label, or as a symbol.
    private func symbol(_ title: String, _ symbol: String, inAll: Bool, _ chosen: Binding<Bool?>) -> some View {
        Picker(title, selection: chosen) {
            Text("As in the whole app (\(inAll ? symbol : "Label"))").tag(Bool?.none)
            Text("Label").tag(Bool?.some(false))
            Text(symbol).tag(Bool?.some(true))
        }
    }
}

/// What came of the settings, as the list itself is behind the form.
private struct WhatShows: View {
    private struct Key: Equatable {
        var data: BoardData
        var settings: SessionListSettings
        var now: Instant?
    }

    let state: BoardState
    let settings: SessionListSettings
    @State private var newest = Memo<Key, Int>()

    var body: some View {
        AtMoment(state: state) { moment in
            let count = newest(Key(data: state.data, settings: settings, now: settings.goesByTime ? moment.now : nil)) {
                SessionList(
                    state.sessions(for: settings), categories: state.data.categories, settings: settings,
                    now: moment.now
                ).count
            }
            FormResult(text: "This shows \(counted(count, "session", "sessions"))")
        }
    }
}

/// At the bottom of a form: what comes of it.
struct FormResult: View {
    let text: String
    /// What it is of, when it also changes by itself: then VoiceOver says it once for each.
    var subject: AnyHashable?
    var isSpoken = true
    @State private var told: AnyHashable?

    var body: some View {
        Text(text)
            .font(.subheadline.weight(.medium))
            // It takes its room from the form, so it stops growing with the text at some size.
            .dynamicTypeSize(...DynamicTypeSize.accessibility2)
            .multilineTextAlignment(.center)
            .frame(maxWidth: .infinity)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(.bar)
            .overlay(alignment: .top) { Divider() }
            .onAppear { told = subject }
            .onChange(of: text) {
                if !isSpoken || (subject != nil && subject == told) { return }
                told = subject
                // After what VoiceOver says of the value that was tapped.
                var said = AttributedString(text)
                said.accessibilitySpeechAnnouncementPriority = .low
                AccessibilityNotification.Announcement(said).post()
            }
    }
}

extension BoardState {
    /// Those that these settings can show: the archived ones too, once they are there.
    func sessions(for settings: SessionListSettings) -> [Session] {
        settings.archived ? data.sessions + (data.archived ?? []) : data.sessions
    }
}
