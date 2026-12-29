import Board
import Meaning
import SwiftUI

/// How much of each account's plan is used: the desktop's Account usage.
struct UsageView: View {
    let shown: ShownView
    let settings: UsageSettings
    @State private var touch = Touch()
    @State private var newest = Memo<Key, [AccountUsage]>()
    @State private var held = Held<[AccountUsage]>()

    private struct Key: Equatable {
        var readings: [UsageReading]
        var sessions: [Session]
        var settings: UsageSettings
        var now: Instant
    }

    var body: some View {
        let data = shown.state.data
        VStack(spacing: 0) {
            if !shown.search.isEmpty { Remark("The search does not reach this list. It shows everything.") }
            // Also of an old copy: a limit starts again while nothing is connected.
            AtMoment(state: shown.state, isAlwaysNow: true) { moment in
                let key = Key(readings: data.usage ?? [], sessions: data.sessions, settings: settings, now: moment.now)
                let newest = newest(key) {
                    AccountUsage.list(key.readings, sessions: key.sessions, settings: settings, now: moment.now)
                }
                let accounts = held.take(newest, isHeld: touch.isOn)
                if accounts.isEmpty {
                    NothingUsed(shown: shown)
                } else {
                    KeptScroll(name: "usage:\(shown.view.id)", look: shown.parts.look, touch: touch) {
                        ForEach(accounts) { AccountRows(account: $0, moment: moment) }
                    }
                }
            }
        }
    }
}

private struct AccountRows: View {
    let account: AccountUsage
    let moment: Moment

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            heading
            VStack(alignment: .leading, spacing: 14) {
                ForEach(account.limits.indices, id: \.self) { LimitRow(limit: account.limits[$0], moment: moment) }
                if let trouble = account.trouble {
                    Text(Texts.usageTrouble(trouble, agent: account.agent)).font(.subheadline)
                }
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            // The heading says why.
            .faded(account.isOld)
        }
    }

    private var heading: some View {
        HStack(spacing: 12) {
            IconPicture(PillField.agent.icon(of: account.agent), .secondary, size: 20).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 2) {
                HStack(spacing: 8) {
                    Text(account.title).font(.headline).atMost(2)
                    Text(Texts.agent(account.agent)).quiet()
                }
                let sessions = account.sessions == 1 ? "1 session" : "\(account.sessions) sessions"
                Text("\(sessions) · \(Texts.readAgo(account.takenAt, now: moment.now))").quiet(lines: 2)
            }
        }
        .frame(maxWidth: .infinity, minHeight: 32, alignment: .leading)
        .padding(.horizontal, 16)
        .padding(.vertical, 8)
        .background(Color.primary.opacity(0.08))
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isHeader)
    }
}

private struct LimitRow: View {
    let limit: UsageLimit
    let moment: Moment

    var body: some View {
        let used = limit.used(at: moment.now)
        let detail = Texts.usageDetail(limit, now: moment.now, in: moment.zone)
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 12) {
                Text(Texts.usageLimit(limit)).frame(maxWidth: .infinity, alignment: .leading)
                if let used {
                    Text(verbatim: "\(used)%").fontWeight(used >= Self.high ? .bold : .regular).monospacedDigit()
                }
            }
            .font(.subheadline)
            if let used { Meter(share: Double(used) / 100, tone: Self.tone(of: used)) }
            if !detail.isEmpty { Text(detail).quiet(lines: 2) }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(
            "\(Texts.usageLimit(limit)): \(Texts.usage(limit, now: moment.now, in: moment.zone))")
    }

    private static let high = 80
    private static let full = 95

    /// As the desktop's bars (src/ui/rows/ShareMeter).
    private static func tone(of percent: Int) -> Tone { percent >= full ? .bad : percent >= high ? .attention : .busy }
}

private struct NothingUsed: View {
    let shown: ShownView

    var body: some View {
        let state = shown.state
        ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                if let readings = state.data.usage {
                    if readings.isEmpty {
                        EmptyList(title: "No usage was read yet", texts: [Self.whoReads])
                    } else {
                        EmptyList(title: "Nothing to show", texts: ["The filter of this view lets nothing through."])
                        ChangeFilter(edit: shown.openForm)
                    }
                } else if state.isLive {
                    EmptyList(title: "The usage of the accounts cannot be loaded")
                } else {
                    EmptyList(title: "This list shows once \(state.collector?.name ?? "") answers.")
                }
            }
        }
    }

    private static let whoReads =
        "Each computer asks Claude Code, Codex and Antigravity how much of an account’s plan is used while a session "
        + "of that account is at work there. The page “General” of the Collector Settings of the computer turns this "
        + "on and off."
}

/// On one page, as it has so few.
struct UsageForm: View {
    let state: BoardState
    @Binding var settings: UsageSettings
    @State private var offered: OfferedValues?

    var body: some View {
        Form {
            Section {
            } footer: {
                Text("Tap a value to show only its accounts. Tap it again to leave them out.")
            }
            FilterFields(fields: [.account, .agent], offered: offered, data: state.data, filter: $settings.filter)
            Section {
                Button("Clear the filter") { settings.filter = SessionFilter() }
                    .disabled(settings.filter == SessionFilter())
            }
            Section {
                Picker("Sort by", selection: $settings.order) {
                    ForEach(UsageOrder.allCases, id: \.self) { Text($0.title) }
                }
                Toggle("Show the limits of single models", isOn: $settings.modelLimits)
            } footer: {
                Text("An account that has only such limits shows them either way.")
            }
        }
        .modifier(OffersValues(state: state, filter: settings.filter, offered: $offered))
    }
}

extension UsageOrder {
    var title: String {
        switch self {
        case .fullest: "Fullest limit first"
        case .name: "Name"
        }
    }
}

#if DEBUG
    #Preview("Usage") { Sample.usage.view }

    #Preview("Form") { Sample.usageForm.view }
#endif
