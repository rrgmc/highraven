import Board
import Meaning
import SwiftUI

/// Each hour of a day with the working time of its sessions: the desktop's Hours.
struct HoursView: View {
    let shown: ShownView
    let settings: HoursSettings

    /// Of its place. After a reset of the look it begins anew, with today.
    static func name(_ look: BoardLook, _ collector: Fingerprint, _ view: String) -> String {
        "\(look.resets) \(collector.text) \(view)"
    }

    var body: some View {
        if let collector = shown.state.collector {
            let desks = shown.parts.hours
            let name = Self.name(shown.parts.look, collector.fingerprint, shown.view.id)
            let place = Binding {
                desks.places[name] ?? HoursPlace()
            } set: {
                desks.places[name] = $0
            }
            let day = place.wrappedValue.day
            let desk = desks.desk(
                of: collector.fingerprint, HoursRequest(day: day, filter: settings.filter, count: settings.count))
            let days = desks.days(of: collector.fingerprint)
            VStack(spacing: 0) {
                DayRow(day: day, loaded: desk.loaded, days: days, isOld: !shown.state.isLive) {
                    place.wrappedValue.day = $0 == days?.today ? nil : $0
                }
                Divider()
                if let answer = desk.loaded.day {
                    HourList(
                        shown: shown, settings: settings, desk: desk, newest: answer, collector: collector,
                        place: place
                    )
                    .id(ObjectIdentifier(desk))
                } else {
                    ScrollView {
                        AboveHours(shown: shown, settings: settings, desk: desk, day: nil, place: place)
                        NotLoaded(state: shown.state, desk: desk, name: collector.name)
                            .id(ObjectIdentifier(desk))
                    }
                    .frame(maxHeight: .infinity)
                }
            }
            .task(id: ObjectIdentifier(desk)) { await desk.follow() }
        }
    }
}

/// The day, with the ones beside it, and all of them behind a tap.
private struct DayRow: View {
    let day: LocalDate?
    let loaded: LoadedHours
    let days: KnownDays?
    let isOld: Bool
    let go: @MainActor (LocalDate) -> Void
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.timeZone) private var zone

    var body: some View {
        let shown = day ?? loaded.day?.day ?? days?.today
        let text = dayText(day, loaded, days, isOld: isOld, now: fixedNow ?? .now, in: zone)
        HStack(spacing: 4) {
            step("The day before", "chevron.backward", shown, by: -1) { shown, days in shown > days.first }
            Menu {
                if let days, let shown {
                    Picker("Day", selection: Binding(get: { shown }, set: { go($0) })) {
                        ForEach(days.all, id: \.self) { Text(Texts.day($0, today: days.today)) }
                    }
                }
            } label: {
                HStack(spacing: 6) {
                    Text(text).font(.headline).multilineTextAlignment(.center)
                    Image(systemName: "chevron.down")
                        .font(.footnote.weight(.semibold))
                        .foregroundStyle(.secondary)
                        .accessibilityHidden(true)
                }
                .frame(maxWidth: .infinity, minHeight: 44)
                .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .disabled(days == nil || shown == nil)
            .accessibilityAddTraits(.isHeader)
            .accessibilityHint("Chooses a day")
            step("The day after", "chevron.forward", shown, by: 1) { shown, days in shown < days.today }
        }
        .padding(.horizontal, 4)
        .onChange(of: text) {
            // After what VoiceOver says of the button that was tapped.
            var said = AttributedString(text)
            said.accessibilitySpeechAnnouncementPriority = .low
            AccessibilityNotification.Announcement(said).post()
        }
    }

    private func step(
        _ title: String, _ symbol: String, _ shown: LocalDate?, by count: Int,
        isThere: (LocalDate, KnownDays) -> Bool
    ) -> some View {
        Button {
            if let shown { go(shown.adding(days: count)) }
        } label: {
            Label(title, systemImage: symbol)
                .labelStyle(.iconOnly)
                .frame(minWidth: 44, minHeight: 44)
                .contentShape(.rect)
        }
        .disabled(!(shown.flatMap { shown in days.map { isThere(shown, $0) } } ?? false))
    }
}

/// What stands over the first hour, and goes with it: with large text there is no room for more than the day.
private struct AboveHours: View {
    let shown: ShownView
    let settings: HoursSettings
    let desk: HoursDesk
    /// Nil until it is loaded.
    let day: HoursDay?
    @Binding var place: HoursPlace
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.timeZone) private var zone

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Beside {
                VStack(alignment: .leading, spacing: 2) {
                    if let day {
                        Text(totalText(day, settings.count)).font(.subheadline.weight(.semibold))
                        Text("\(Texts.counted(settings.count)) of all sessions together").quiet(lines: 4)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .accessibilityElement(children: .combine)
                if place.day != nil {
                    Button("Today") { place.day = nil }
                        .buttonStyle(.bordered)
                        .accessibilityLabel("Back to today")
                }
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
            if !shown.search.isEmpty { Remark("The search does not look in the hours. Their filter does.") }
            if day != nil { whatIsWrong }
        }
    }

    /// Of hours that may not be true any more.
    @ViewBuilder
    private var whatIsWrong: some View {
        let from = "These hours are from \(Texts.moment(desk.loaded.at, now: fixedNow ?? .now, in: zone))."
        if !shown.state.isLive {
            // The line at the top says why there is no connection.
            Remark(from)
        } else if let failure = desk.loaded.failure {
            TryAgain("\(failure.text(shown.state.collector?.name ?? "")) \(from)", desk.tryAgain)
        }
    }
}

/// What stands in place of the hours until there are some.
private struct NotLoaded: View {
    let state: BoardState
    let desk: HoursDesk
    let name: String
    /// For longer than one notices.
    @State private var isSlow = false

    var body: some View {
        VStack(spacing: 0) {
            if !state.isLive {
                Remark("The hours of this day were not loaded. They show once \(name) answers.")
            } else if let failure = desk.loaded.failure {
                TryAgain(failure.text(name), desk.tryAgain)
            } else if isSlow {
                Remark("Loading…")
            }
        }
        .frame(maxWidth: .infinity, minHeight: 1)
        .task {
            try? await Task.sleep(for: .milliseconds(300))
            if !Task.isCancelled { isSlow = true }
        }
    }
}

private struct HourList: View {
    let shown: ShownView
    let settings: HoursSettings
    let desk: HoursDesk
    let newest: HoursDay
    let collector: ShownCollector
    @Binding var place: HoursPlace
    @State private var touch = Touch()
    @State private var held = Held<HoursDay>()
    @Environment(\.timeZone) private var zone

    var body: some View {
        let day = held.take(newest, isHeld: touch.isOn)
        let name = "view:\(shown.view.id) \(place.day?.description ?? "today")"
        KeptScroll(name: name, look: shown.parts.look, touch: touch) {
            AboveHours(shown: shown, settings: settings, desk: desk, day: day, place: $place).id("total")
            ForEach(rows(of: day)) { row in
                switch row {
                case .hour(let hour, let name): heading(hour, name, of: day)
                case .session(let one, let hour, let name):
                    line(one, isCurrent: hour.isCurrent, showsTimes: place.unfolded.contains(name))
                }
            }
            if day.hours.allSatisfy(\.sessions.isEmpty) { nothing(on: day).id("nothing") }
            Color.clear.frame(height: 16).id("end")
        }
    }

    private enum Row: Identifiable {
        case hour(Hour, name: String)
        case session(HourSession, in: Hour, name: String)

        var id: String {
            switch self {
            case .hour(_, let name): "h:\(name)"
            case .session(let one, _, let name): "s:\(name) \(one.id)"
            }
        }
    }

    private func rows(of day: HoursDay) -> [Row] {
        day.hours.enumerated().flatMap { at, hour in
            let name = hour.start?.text ?? "\(at)"
            return [Row.hour(hour, name: name)] + hour.sessions.map { Row.session($0, in: hour, name: name) }
        }
    }

    private func heading(_ hour: Hour, _ name: String, of day: HoursDay) -> some View {
        HourHeading(
            hour: hour, span: hour.span(of: day.day, in: zone), spoken: hour.span(of: day.day, in: zone, to: " to "),
            count: settings.count, isUnfolded: place.unfolded.contains(name)
        ) {
            if place.unfolded.remove(name) == nil { place.unfolded.insert(name) }
        }
    }

    private func line(_ one: HourSession, isCurrent: Bool, showsTimes: Bool) -> some View {
        let isSelected = one.id == shown.selected
        let content = HourLine(
            one: one, isCurrent: isCurrent, showsMachine: settings.showsMachine,
            times: showsTimes ? timeTexts(of: one, settings.count) : [])
        return VStack(spacing: 0) {
            // The menu is of what the board has, so not of one that was put away since.
            if let session = shown.state.data.session(one.id) {
                SessionButton(session: session, isSelected: isSelected) { content }
            } else {
                OpenButton(target: SessionTarget(one.id, of: collector.fingerprint), isSelected: isSelected) {
                    content
                }
            }
            Divider()
        }
    }

    /// The filter is told of only where there is one, as on the desktop.
    @ViewBuilder
    private func nothing(on day: HoursDay) -> some View {
        let isFiltered = settings.filter != SessionFilter()
        if isFiltered {
            VStack(alignment: .leading, spacing: 0) {
                EmptyList(
                    title: "Nothing on this day passes the filter",
                    texts: shown.state.missingCategories(settings.filter))
                ChangeFilter(edit: shown.openForm)
            }
        } else if day.hours.isEmpty {
            EmptyList(title: "Nothing happened on this day")
        }
    }
}

/// A tap shows the times of its sessions, which the desktop has in tooltips.
private struct HourHeading: View {
    let hour: Hour
    let span: String
    let spoken: String
    let count: HoursCount
    let isUnfolded: Bool
    let fold: () -> Void

    var body: some View {
        Button(action: fold) {
            VStack(alignment: .leading, spacing: 4) {
                HStack(spacing: 8) {
                    Beside {
                        HStack(alignment: .firstTextBaseline, spacing: 8) {
                            Text(span).font(.headline).accessibilityLabel(spoken)
                            if hour.isCurrent { Text("now").quiet() }
                        }
                        .frame(maxWidth: .infinity, alignment: .leading)
                        Text(Texts.duration(seconds: hour.counted)).font(.headline)
                    }
                    Image(systemName: isUnfolded ? "chevron.up" : "chevron.down")
                        .font(.footnote.weight(.semibold))
                        .foregroundStyle(.secondary)
                        .accessibilityHidden(true)
                }
                if hour.needsInput > 0 || hour.stuck > 0 || hour.ended > 0 {
                    Flow {
                        if hour.needsInput > 0 {
                            Badge(counted(hour.needsInput, "needs input", "need input"), .attention)
                        }
                        if hour.stuck > 0 { Badge("\(hour.stuck) possibly stuck", .neutral) }
                        if hour.ended > 0 { Text("\(hour.ended) ended").quiet() }
                    }
                }
                if isUnfolded {
                    Text(
                        hour.sessions.isEmpty
                            ? "It lists no session."
                            : "\(Texts.counted(count)) of the sessions it lists, together"
                    )
                    .quiet(lines: 4)
                    .multilineTextAlignment(.leading)
                }
            }
            .frame(maxWidth: .infinity, minHeight: 28, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
            .contentShape(.rect)
        }
        .buttonStyle(Tappable())
        .background(Color.primary.opacity(0.08))
        // An hour without a session is followed by the next one at once.
        .overlay(alignment: .bottom) { Divider() }
        .accessibilityAddTraits(.isHeader)
        .accessibilityHint(isUnfolded ? "Hides the times of its sessions" : "Shows the times of its sessions")
    }
}

/// With how the session was at the end of the hour, where its summary changed in it.
private struct HourLine: View {
    let one: HourSession
    let isCurrent: Bool
    let showsMachine: Bool
    /// Empty while the hour is folded.
    let times: [String]

    var body: some View {
        let _ = drawn("hour line")
        VStack(alignment: .leading, spacing: 2) {
            Beside(alignment: .firstTextBaseline, spacing: 12) {
                Text(one.title.isEmpty ? "(no title)" : one.title)
                    .font(.subheadline.weight(.semibold))
                    .atMost(2)
                    .frame(maxWidth: .infinity, alignment: .leading)
                if one.counted > 0 { Text(Texts.duration(seconds: one.counted)).quiet() }
            }
            let state = one.state.map { one.isStuck ? "Possibly stuck" : Texts.state($0) }
            let place = joined(one.project.withoutOwner, showsMachine ? one.machine : nil)
            if state != nil || !place.isEmpty {
                HStack(spacing: 6) {
                    if let state = one.state { Dot(one.isStuck ? Tone.attention.mark : Tone(state).mark) }
                    Text(joined(state, place))
                        .quiet(lines: 2)
                        .accessibilityLabel(
                            joined(state.map { isCurrent ? $0 : "\($0) at the end of the hour" }, place, by: ", "))
                }
            }
            let summary = one.summary.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            if !summary.isEmpty { Text(summary).quiet(lines: 2) }
            ForEach(times, id: \.self) { Text($0).font(.footnote).atMost(4) }
        }
        .multilineTextAlignment(.leading)
        .padding(.leading, 24)
        .padding(.trailing, 16)
        .padding(.vertical, 8)
    }
}

#if DEBUG
    #Preview("Hours") { Sample.hoursUnfolded.view }
#endif
