import Board
import Meaning
import SwiftUI

/// The desktop's settings of a list of sessions, with its names, choices and defaults.
struct SessionsForm: View {
    let state: BoardState
    @Binding var settings: SessionListSettings
    let layouts: LayoutDesk
    var start = FormTab.filter(.status)
    @Environment(\.parts) private var parts

    var body: some View {
        FilterForm(
            state: state, filter: $settings.filter, archived: $settings.archivedChoice, ownTitle: "View", chosen: start
        ) {
            GroupLevels(
                group: $settings.group, hasIcons: $settings.groupIcons,
                about: "A project, a machine, an account or an agent has the icon of its pill.")
            order
            layout
        }
        .safeAreaInset(edge: .bottom, spacing: 0) { WhatShows(state: state, settings: settings) }
        .task(id: settings.archived) {
            if settings.archived { await parts?.board.keepArchived() }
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
            } else {
                Picker("Then by", selection: $settings.thenBy) {
                    ForEach(SessionOrder.seconds, id: \.self) { Text($0.title) }
                }
                Picker("Direction", selection: $settings.thenReversed) {
                    ForEach([false, true], id: \.self) { Text(settings.thenBy.direction(reversed: $0)) }
                }
            }
            if settings.order == .status {
                Picker("Finished", selection: $settings.finished) {
                    ForEach(FinishedPlace.allCases, id: \.self) { Text($0.title) }
                }
            }
            Toggle("Needs input first", isOn: $settings.needsInputFirst)
            Toggle("Favorites first", isOn: $settings.favoritesFirst)
            Toggle("Muted and on hold last", isOn: $settings.heldLast)
        }
    }

    @ViewBuilder
    private var layout: some View {
        Section {
            LayoutPicker(layouts: layouts.layouts, chosen: $settings.layout)
            NavigationLink("Session layouts") { LayoutsPage(desk: layouts) }
        } footer: {
            Text("How the sessions look, and which parts they have.")
        }
        Section("Preview") {
            LayoutPreview(look: layouts.layouts.used(settings.layout).look, rows: layouts.layouts.rows)
                .listRowInsets(EdgeInsets())
        }
    }
}

/// A row for each level, and one more for the next.
struct GroupLevels: View {
    @Binding var group: [GroupLevel]
    @Binding var hasIcons: Bool
    /// Which icons they are.
    let about: String

    var body: some View {
        Section {
            ForEach(0..<group.levelsOffered, id: \.self) { depth in
                Picker(depth == 0 ? "Group by" : "Level \(depth + 1) of the groups", selection: level(at: depth)) {
                    ForEach([nil] + group.choices(at: depth), id: \.self) { level in
                        Text(GroupLevel.text(level, at: depth)).tag(level)
                    }
                }
            }
            Toggle("Show the icons of the groups", isOn: $hasIcons)
        } footer: {
            Text(about)
        }
    }

    private func level(at depth: Int) -> Binding<GroupLevel?> {
        Binding {
            group.level(at: depth)
        } set: {
            group = group.with($0, at: depth)
        }
    }
}

/// What came of the settings, as the list itself is behind the form.
struct WhatShows: View {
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
                    state.sessions(for: settings), categories: state.data.categories, attention: state.data.attention,
                    settings: settings, now: moment.now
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
    /// Those that these settings can show: the archived ones too, once they are there. With a group, only those
    /// in it.
    func sessions(for settings: SessionListSettings, inside: GroupPlace? = nil) -> [Session] {
        let sessions = settings.archived ? data.sessions + (data.archived ?? []) : data.sessions
        return inside.map { sessions.filter($0.holds) } ?? sessions
    }
}
