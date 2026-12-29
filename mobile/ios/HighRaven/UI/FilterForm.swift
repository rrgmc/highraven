import Board
import Meaning
import SwiftUI

/// The tabs of a form.
enum FormTab: Hashable {
    case filter(FilterPart)
    /// What its type has of its own.
    case own
}

/// The form of every type of view: its filter in two tabs, how things go and where, and after them a tab for
/// what the type has of its own. Each tab has a scroll of its own.
struct FilterForm<Own: View>: View {
    let state: BoardState
    @Binding var filter: SessionFilter
    /// Of the sessions alone. It stands among the states.
    var archived: Binding<Choice>?
    /// Of the last tab.
    let ownTitle: String
    @State var chosen = FormTab.filter(.status)
    @ViewBuilder var own: Own
    /// Nil until the form is there.
    @State private var offered: OfferedValues?

    var body: some View {
        VStack(spacing: 0) {
            TabRow(shown: chosen) {
                ForEach(FilterPart.allCases, id: \.self) { part in
                    tab(
                        .filter(part), part.title, isMarked: part.isSet(in: filter) || part == .status && isOnlyArchived
                    )
                }
                tab(.own, ownTitle)
            }
            Form {
                switch chosen {
                case .filter(let part): fields(of: part)
                case .own: own
                }
            }
            .id(chosen)
        }
        .modifier(OffersValues(state: state, filter: filter, offered: $offered))
    }

    private var isOnlyArchived: Bool { archived?.wrappedValue == .only }

    private func tab(_ tab: FormTab, _ title: String, isMarked: Bool = false) -> some View {
        TabButton(text: title, isShown: tab == chosen, mark: isMarked ? "Filters by something here" : nil) {
            chosen = tab
        }
        .id(tab)
    }

    @ViewBuilder
    private func fields(of part: FilterPart) -> some View {
        Section {
        } footer: {
            Text("Tap a value to show only its sessions. Tap it again to leave them out.")
        }
        FilterFields(fields: part.fields, offered: offered, data: state.data, filter: $filter, archived: archived)
        if part == .status {
            Section {
                Picker("Last active", selection: $filter.maxAge) {
                    ForEach(filter.ages, id: \.self) { Text(Texts.maxAge($0).capitalizedFirst) }
                }
            }
        }
        Section {
            // Of both tabs.
            Button("Clear the filter") {
                filter = SessionFilter()
                // With the others, they are no filter.
                if isOnlyArchived { archived?.wrappedValue = .not }
            }
            .disabled(filter == SessionFilter() && !isOnlyArchived)
        }
    }
}

/// Works out what a form offers, for as long as it is open.
struct OffersValues: ViewModifier {
    /// When the values are other ones as a whole.
    private struct Source: Hashable {
        var collector: Fingerprint?
        var isLive: Bool
        var hasArchived: Bool
    }

    let state: BoardState
    let filter: SessionFilter
    /// Nil until the form is there.
    @Binding var offered: OfferedValues?

    func body(content: Content) -> some View {
        content.onChange(of: source, initial: true) {
            let sessions = state.data.sessions + (state.data.archived ?? [])
            let values = FilterValues(
                sessions: sessions, categories: state.data.categories, attention: state.data.attention,
                oldProjects: state.data.looks.map { oldProjects(sessions, looks: $0, now: .now) } ?? [])
            if offered == nil { offered = OfferedValues(values, filter) } else { offered?.renew(values, filter) }
        }
    }

    private var source: Source {
        Source(
            collector: state.collector?.fingerprint, isLive: state.isLive, hasArchived: state.data.archived != nil)
    }
}

/// Those of the fields that have something to choose, a section each.
struct FilterFields: View {
    let fields: [FilterField]
    let offered: OfferedValues?
    let data: BoardData
    @Binding var filter: SessionFilter
    /// Of the sessions alone. It stands among the statuses.
    var archived: Binding<Choice>?

    var body: some View {
        if let offered {
            ForEach(fields.filter { offered.offers($0, in: filter) }, id: \.self) { field in
                FieldValues(
                    field: field, values: offered.values(of: field, in: filter), data: data, filter: $filter,
                    archived: field == .status ? archived : nil)
            }
        }
    }
}

/// The values of one field, each of which can be asked for or left out.
private struct FieldValues: View {
    let field: FilterField
    let values: [FilterValue]
    /// Which categories, levels and switches there are.
    let data: BoardData
    @Binding var filter: SessionFilter
    /// After the values, where there is a choice.
    let archived: Binding<Choice>?

    var body: some View {
        Section {
            if values.isEmpty {
                Text("None yet").foregroundStyle(.secondary)
            } else {
                Flow(spacing: 8, lineSpacing: 8) {
                    ForEach(values, id: \.value) { value in
                        let choice = filter.choice(of: field, value.value)
                        ValueChip(
                            text: field.text(of: value.value, data.attention),
                            spoken: field.spoken(of: value.value, data.attention), dot: dot(of: value.value),
                            // As in the rows.
                            shape: field == .status ? DotShape(status: value.value) : .round,
                            choice: choice, isGone: value.isGone
                        ) {
                            // Of what is chosen by then.
                            filter.choose(field, value.value, filter.choice(of: field, value.value).next)
                        }
                    }
                    if let archived {
                        ValueChip(
                            text: Texts.hidden, spoken: Texts.hidden, dot: Tone(StatusKind.ended).mark, shape: .round,
                            choice: archived.wrappedValue, isGone: false
                        ) {
                            archived.wrappedValue = archived.wrappedValue.next
                        }
                    }
                }
                .padding(.vertical, 4)
            }
        } header: {
            Text(field.title)
        } footer: {
            if values.contains(where: \.isGone) { Text("With a broken outline: no session has it now.") }
        }
    }

    private func dot(of value: String) -> Color? {
        switch field {
        case .status:
            // An approval is a part of what needs me.
            (value == SessionFilter.needsApproval ? .needsYou : StatusKind(rawValue: value)).map { Tone($0).mark }
        case .category:
            data.categories.categories.first { $0.name.lowercased() == value.lowercased() }
                .flatMap { RGB(text: $0.color) }.map(Color.init)
        default: nil
        }
    }
}

/// From "any" to "only this" to "not this". No control of the system has three such states.
private struct ValueChip: View {
    let text: String
    let spoken: String
    let dot: Color?
    let shape: DotShape
    let choice: Choice
    let isGone: Bool
    let tap: () -> Void
    @ScaledMetric(relativeTo: .subheadline) private var room = 14.0

    var body: some View {
        Button(action: tap) {
            HStack(spacing: 6) {
                // With room for the mark in every state, so that a tap moves nothing.
                ZStack {
                    switch choice {
                    case .any: if let dot { Dot(dot, shape: shape) }
                    case .only: Image(systemName: "checkmark")
                    case .not: Image(systemName: "xmark")
                    }
                }
                .font(.caption.bold())
                .frame(width: room, height: room)
                Text(text)
                    .font(.subheadline)
                    .strikethrough(choice == .not)
                    .atMost(2)
                    .multilineTextAlignment(.leading)
            }
            .foregroundStyle(tone?.ink ?? (isGone ? .secondary : .primary))
            .padding(.leading, 10)
            .padding(.trailing, 14)
            .padding(.vertical, 6)
            .frame(minHeight: 36)
            .background { outline.fill(tone?.fill ?? .clear) }
            .overlay {
                outline.strokeBorder(
                    tone?.mark ?? Color(.systemGray2), style: StrokeStyle(lineWidth: 1, dash: isGone ? [4, 3] : []))
            }
            .contentShape(outline)
        }
        // Else a tap anywhere in the row would be one on each of them.
        .buttonStyle(.plain)
        .accessibilityLabel(isGone ? "\(spoken), which no session has now" : spoken)
        .accessibilityValue(choice.spoken)
        .accessibilityHint(choice.hint)
    }

    private var outline: RoundedRectangle { RoundedRectangle(cornerRadius: 18) }

    private var tone: Tone? {
        switch choice {
        case .any: nil
        case .only: .busy
        case .not: .bad
        }
    }
}

extension String {
    var capitalizedFirst: String { prefix(1).uppercased() + dropFirst() }
}
