import Board
import Meaning
import SwiftUI

/// The desktop's settings of the hours, with what it has in tooltips under each. Its tabs View and Time are
/// one here, as the first has a single switch.
struct HoursForm: View {
    fileprivate enum Field { case wait, least }

    let state: BoardState
    @Binding var settings: HoursSettings
    var start = FormTab.filter(.state)
    @FocusState private var field: Field?

    var body: some View {
        FilterForm(state: state, filter: $settings.filter, ownTitle: "Time and view", chosen: start) {
            counted
            listed
            Section { Toggle("Show the machine", isOn: $settings.showsMachine) }
        } more: {
        }
        .toolbar {
            // The keyboard for numbers has no key that ends it.
            ToolbarItemGroup(placement: .keyboard) {
                Spacer()
                Button("Close the keyboard", systemImage: "keyboard.chevron.compact.down") { field = nil }
            }
        }
        .safeAreaInset(edge: .bottom, spacing: 0) { WhatCounts(state: state, settings: settings) }
    }

    @ViewBuilder
    private var counted: some View {
        Section {
            Picker("Count", selection: $settings.count.waiting) {
                Text("Working").tag(false)
                Text("Working and waiting for my answer").tag(true)
            }
            .pickerStyle(.inline)
            .labelsHidden()
        } header: {
            Text("Count")
        } footer: {
            Text(
                "Waiting for my answer is the time that a session waited on a question, a permission prompt or an "
                    + "error. A finished turn is idle either way.")
        }
        Section {
            MinutesRow(
                title: "Longest wait", time: $settings.count.longestWait, most: HoursCount.mostWait,
                zero: "No limit", field: $field, own: .wait
            )
            .disabled(!settings.count.waiting)
        } footer: {
            Text(
                "A wait for my answer counts for this long at most, so that a question left unanswered overnight "
                    + "does not add the night. 0 is no limit.")
        }
        Section {
            Toggle(
                "Count the time while only its subagents or its own tasks run as working",
                isOn: $settings.count.background)
        } footer: {
            Text("Off, a session that mostly hands work to subagents and waits on CI shows much less.")
        }
    }

    @ViewBuilder
    private var listed: some View {
        Section("An hour lists") {
            Picker("An hour lists", selection: $settings.count.list) {
                Text("Those that worked in it").tag(HoursList.worked)
                Text("Those whose summary changed, and those that worked").tag(HoursList.summaryOrWorked)
            }
            .pickerStyle(.inline)
            .labelsHidden()
        }
        Section {
            MinutesRow(
                title: "Least time in the hour", time: $settings.count.least, most: HoursCount.mostLeast,
                field: $field, own: .least)
        } footer: {
            Text("A session that worked counts at least this long in an hour to be listed in it.")
        }
    }
}

/// Any whole number of minutes, as the desktop takes it. It counts as soon as it is one that can be.
private struct MinutesRow: View {
    let title: String
    @Binding var time: Duration
    let most: Int
    /// What 0 is called, where that is no time but none.
    var zero: String?
    let field: FocusState<HoursForm.Field?>.Binding
    let own: HoursForm.Field
    @State private var typed = ""
    @Environment(\.isEnabled) private var isEnabled
    @ScaledMetric(relativeTo: .body) private var room = 64.0

    var body: some View {
        let isWrong = typed != minutes && HoursCount.minutes(typed, most: most) == nil
        VStack(alignment: .leading, spacing: 4) {
            Beside {
                Text(title).frame(maxWidth: .infinity, alignment: .leading).accessibilityHidden(true)
                HStack(spacing: 8) {
                    TextField("0", text: $typed)
                        .keyboardType(.numberPad)
                        .multilineTextAlignment(.trailing)
                        .textFieldStyle(.roundedBorder)
                        .frame(width: room)
                        .focused(field, equals: own)
                        .accessibilityLabel("\(title), in minutes")
                    Text("min").foregroundStyle(.secondary).fixedSize().accessibilityHidden(true)
                }
            }
            if isWrong {
                Text(verbatim: "A whole number from 0 to \(most)").font(.footnote).foregroundStyle(.red)
            } else if let zero, minutes == "0" {
                Text(zero).quiet()
            }
        }
        .opacity(isEnabled ? 1 : 0.5)
        .onAppear { typed = minutes }
        .onChange(of: typed) {
            // One that was stored with seconds, or beyond the most, stays until another is typed.
            if typed != minutes, let new = HoursCount.minutes(typed, most: most) { time = new }
        }
        .onChange(of: field.wrappedValue) { if field.wrappedValue != own { typed = minutes } }
    }

    private var minutes: String { "\(time.components.seconds / 60)" }
}

/// What comes of it today, while the hours themselves are behind the form.
private struct WhatCounts: View {
    let state: BoardState
    let settings: HoursSettings
    @Environment(\.parts) private var parts

    var body: some View {
        if let parts, let collector = state.collector?.fingerprint {
            let request = HoursRequest(filter: settings.filter, count: settings.count)
            let desk = parts.hours.desk(of: collector, request)
            let day = desk.loaded.day
            Group {
                if day != nil || (state.isLive && desk.loaded.failure == nil) {
                    FormResult(
                        text: "Today: \(day.map { totalText($0, settings.count) } ?? "Loading…")", subject: request,
                        isSpoken: day != nil)
                }
            }
            .frame(maxWidth: .infinity, minHeight: 1)
            .task(id: ObjectIdentifier(desk)) { await desk.follow() }
        }
    }
}

#if DEBUG
    #Preview("Form") { Sample.hoursForm.view }
#endif
