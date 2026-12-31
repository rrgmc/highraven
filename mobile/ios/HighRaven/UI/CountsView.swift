import Board
import Meaning
import SwiftUI

/// How many sessions each group has, as colored boxes: the desktop's Session counts. A tap on one lists its
/// sessions.
struct CountsView: View {
    let shown: ShownView
    let settings: SessionCountsSettings

    var body: some View {
        let id = shown.view.id
        let look = shown.parts.look
        Group {
            // With other groups there is no such one.
            if let open = look.openGroups[id], open.place.levels == settings.group {
                VStack(spacing: 0) {
                    GroupBar(group: open) { look.openGroups[id] = nil }
                    SessionsOfGroup(shown: shown, settings: settings, inside: open.place)
                        .id(GroupList(settings: settings, place: open.place))
                }
            } else {
                CountsBoard(shown: shown, settings: settings) { look.openGroups[id] = $0 }
            }
        }
        .task(id: settings.archived) {
            if settings.archived { await shown.parts.board.keepArchived() }
        }
    }

    private struct GroupList: Hashable {
        var settings: SessionCountsSettings
        var place: GroupPlace
    }
}

/// What the list below is of, and the way back.
private struct GroupBar: View {
    let group: OpenGroup
    let back: () -> Void

    var body: some View {
        Button(action: back) {
            HStack(spacing: 8) {
                Image(systemName: "chevron.backward")
                    .font(.body.weight(.semibold))
                    .foregroundStyle(.tint)
                    .accessibilityHidden(true)
                Text(group.name)
                    .font(.headline)
                    .atMost(2)
                    .multilineTextAlignment(.leading)
                    .accessibilityLabel(group.fullName)
            }
            .frame(maxWidth: .infinity, minHeight: 28, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
            .contentShape(.rect)
        }
        .buttonStyle(Tappable())
        .background(Color.headingBand)
        .accessibilityAddTraits(.isHeader)
        .accessibilityHint("Goes back to the counts")
    }
}

private struct SessionsOfGroup: View {
    let shown: ShownView
    let inside: GroupPlace
    /// What is folded here is not kept: it is a look into a group, and no view of its own.
    @State private var list: SessionListSettings

    init(shown: ShownView, settings: SessionCountsSettings, inside: GroupPlace) {
        self.shown = shown
        self.inside = inside
        var list = settings.asList
        list.group = inside.inner
        _list = State(initialValue: list)
    }

    var body: some View {
        if shown.state.sessions(for: list, inside: inside).isEmpty {
            EmptyList(title: "No sessions here now", texts: ["This group had some before."])
                .frame(maxHeight: .infinity, alignment: .top)
        } else {
            SessionsView(
                state: shown.state, settings: list, name: "group:\(shown.view.id):\(inside.path)", search: shown.search,
                look: shown.parts.look, selected: shown.selected, inside: inside, change: { $0(&list) },
                edit: shown.openForm)
        }
    }
}

private struct CountsBoard: View {
    let shown: ShownView
    let settings: SessionCountsSettings
    let open: (OpenGroup) -> Void
    @State private var touch = Touch()
    @State private var newest = Memo<Key, SessionCounts>()
    @State private var held = Held<SessionCounts>()
    @State private var width = 0.0

    private struct Key: Equatable {
        var data: BoardData
        var settings: SessionCountsSettings
        var search: SessionSearch
        var now: Instant?
    }

    var body: some View {
        let state = shown.state
        let list = settings.asList
        AtMoment(state: state) { moment in
            let newest = newest(
                // Only with a filter by time does a minute move a session.
                Key(data: state.data, settings: settings, search: shown.search, now: list.goesByTime ? moment.now : nil)
            ) {
                SessionCounts(
                    state.sessions(for: list), categories: state.data.categories, attention: state.data.attention,
                    looks: state.data.looks ?? PillLooks(), settings: settings, now: moment.now, search: shown.search)
            }
            let counts = held.take(newest, isHeld: touch.isOn)
            if counts.count == 0 {
                // It says why, as the list of the same sessions does.
                SessionsView(
                    state: state, settings: list, name: "none:\(shown.view.id)", search: shown.search,
                    look: shown.parts.look, change: { _ in }, edit: shown.openForm)
            } else {
                KeptScroll(name: "counts:\(shown.view.id)", look: shown.parts.look, touch: touch) {
                    if list.archived && state.data.archived == nil { ArchivedMissing().id("h:archived") }
                    parts(of: counts)
                }
                .onGeometryChange(for: Double.self, of: { $0.size.width }) { width = $0 }
            }
        }
        .task(id: settings.groupIcons) { if settings.groupIcons { await PillIcons.shared.read() } }
    }

    private static let margin = 16.0

    @ViewBuilder
    private func parts(of counts: SessionCounts) -> some View {
        let boxes = CountBoxes(counts: counts, settings: settings, looks: shown.state.data.looks ?? PillLooks(), open: open)
        ForEach(rows(of: counts), id: \.id) { row in
            Group {
                switch row.kind {
                case .heading(let group):
                    boxes.name(group)
                        .padding(.horizontal, 8)
                        .background(Color.primary.opacity(0.08), in: .rect(cornerRadius: 8))
                        .padding(.leading, 8 * Double(group.depth))
                case .group(let group): boxes.group(group)
                case .cards(let groups): boxes.cards(groups)
                case .table(let groups):
                    CountsTable(boxes: boxes, groups: groups, width: max(0, width - 2 * Self.margin))
                }
            }
            .padding(.horizontal, Self.margin)
            .padding(.vertical, 8)
        }
    }

    private struct Row {
        enum Kind {
            case heading(SessionList.GroupRow)
            case group(SessionCounts.Named)
            case cards([SessionCounts.Named])
            case table([SessionCounts.Named])
        }

        let id: String
        let kind: Kind
    }

    private func rows(of counts: SessionCounts) -> [Row] {
        counts.parts(settings.group).flatMap { part -> [Row] in
            switch part {
            case .heading(let group): return [Row(id: "h:" + group.path, kind: .heading(group))]
            case .block(let groups):
                let id = groups.first?.row?.path ?? ""
                // A table without names has only boxes.
                if settings.look == .table, groups.first?.row != nil { return [Row(id: "t:" + id, kind: .table(groups))] }
                if settings.look == .cards { return [Row(id: "c:" + id, kind: .cards(groups))] }
                return groups.map { Row(id: "g:" + ($0.row?.path ?? ""), kind: .group($0)) }
            }
        }
    }
}

/// What the looks have in common.
@MainActor
private struct CountBoxes {
    let counts: SessionCounts
    let settings: SessionCountsSettings
    let looks: PillLooks
    let open: (OpenGroup) -> Void

    /// What stands before a name, where the settings ask for it and the group has one.
    func mark(of row: SessionList.GroupRow) -> GroupMark? {
        if !settings.groupIcons { return nil }
        let field = row.value.isEmpty ? nil : PillField(row.level)
        let id = row.icon.isEmpty ? field.map { looks.look(of: $0.rawValue, row.value).icon } ?? "" : row.icon
        if let picture = PillIcons.shared.picture(looks.image(of: id)) { return .picture(picture) }
        if let chosen = PillIcons.shared.icon(id) { return .chosen(chosen) }
        guard let field, field.hasLogo(row.value) else { return nil }
        return .logo(field.icon(of: row.value))
    }

    func name(_ row: SessionList.GroupRow, lines: Int = 2) -> some View {
        button(row) {
            HStack(spacing: 8) {
                Dot(Tint(row).mark)
                if let mark = mark(of: row) { MarkPicture(mark: mark, row: row, size: 16) }
                Text(row.label).font(.headline).atMost(lines).multilineTextAlignment(.leading)
                Text("\(row.count)").font(.headline).foregroundStyle(.secondary)
            }
            .frame(maxWidth: .infinity, minHeight: 36, alignment: .leading)
            .contentShape(.rect)
        }
        .accessibilityAddTraits(.isHeader)
    }

    func group(_ group: SessionCounts.Named) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            if let row = group.row { name(row) }
            EvenBoxes(least: 64, most: 200) {
                ForEach(group.boxes, id: \.path) { box in
                    if settings.look == .lines { small(box) } else { large(box) }
                }
            }
        }
    }

    /// Side by side where the window has room for more than one.
    func cards(_ groups: [SessionCounts.Named]) -> some View {
        EvenBoxes(least: 260, most: 260, gap: 12) {
            ForEach(groups, id: \.row?.path) { one in
                group(one)
                    .padding(.horizontal, 12)
                    .padding(.top, 4)
                    .padding(.bottom, 12)
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
                    .background(Color.primary.opacity(0.03), in: .rect(cornerRadius: 12))
                    .overlay { RoundedRectangle(cornerRadius: 12).strokeBorder(Color.primary.opacity(0.15)) }
            }
        }
    }

    func cell(_ row: SessionList.GroupRow) -> some View {
        box(row, alignment: .center) { Text("\(row.count)").font(.headline).padding(.horizontal, 2) }
    }

    private var side: Alignment { settings.centered ? .center : .leading }

    private func large(_ row: SessionList.GroupRow) -> some View {
        box(row, alignment: side) {
            VStack(alignment: settings.centered ? .center : .leading, spacing: 0) {
                Text("\(row.count)").font(.title2.weight(.semibold)).fixedSize()
                boxName(row)
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)
        }
    }

    private func small(_ row: SessionList.GroupRow) -> some View {
        box(row, alignment: side) {
            HStack(spacing: 6) {
                Text("\(row.count)").font(.subheadline.bold()).fixedSize()
                boxName(row)
            }
            .padding(.horizontal, 10)
            .frame(minHeight: 40)
        }
    }

    private func boxName(_ row: SessionList.GroupRow) -> some View {
        HStack(spacing: 4) {
            if let mark = mark(of: row) { MarkPicture(mark: mark, row: row, size: 12, tint: Tint(row)) }
            BoxName(text: row.label)
        }
    }

    private func box(
        _ row: SessionList.GroupRow, alignment: Alignment, @ViewBuilder _ content: () -> some View
    ) -> some View {
        let tint = Tint(row)
        return button(row) {
            content()
                .lineLimit(1)
                .foregroundStyle(tint.ink)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: alignment)
                .background(tint.fill, in: .rect(cornerRadius: 8))
                .contentShape(.rect(cornerRadius: 8))
        }
    }

    private func button(_ row: SessionList.GroupRow, @ViewBuilder _ label: () -> some View) -> some View {
        let group = OpenGroup(
            place: GroupPlace(levels: settings.group, path: row.path), name: counts.name(of: row),
            fullName: counts.fullName(of: row))
        return Button {
            open(group)
        } label: {
            label()
        }
        .buttonStyle(BoxButton())
        .accessibilityElement()
        .accessibilityAddTraits(.isButton)
        .accessibilityLabel(row.spoken(group.fullName))
        .accessibilityHint("Shows its sessions")
        .accessibilityAction { open(group) }
    }
}

private enum GroupMark {
    /// An image from a file.
    case picture(UIImage)
    case chosen(PillIcons.Chosen)
    /// The app's own drawing for an agent.
    case logo(DrawnIcon)
}

/// The icon of a group. In a box, which has a `tint`, it has the color of the text.
private struct MarkPicture: View {
    let mark: GroupMark
    let row: SessionList.GroupRow
    let size: Double
    var tint: Tint?
    @Environment(\.colorScheme) private var scheme

    var body: some View {
        switch mark {
        case .picture(let image): ImagePicture(image, size: size)
        case .chosen(let chosen): IconPicture(chosen.drawn, chosen.icon.ownColor(on: ground).map(Color.init) ?? ink, size: size)
        case .logo(let drawn): IconPicture(drawn, ink, size: size)
        }
    }

    private var isDark: Bool { scheme == .dark }

    private var ink: Color {
        tint?.ink ?? PillField(row.level).map { Color($0.tint(isDark: isDark)) } ?? .secondary
    }

    private var ground: RGB {
        let screen = RGB.screen(isDark: isDark)
        guard let own = tint?.own else { return screen }
        return screen.mixed(with: own, by: Tint.share(isDark: isDark))
    }
}

/// The name in a box. Asked for the least width that it needs, it says where about 8 letters can still be read. With
/// fewer, names are hard to tell apart.
private struct BoxName: View {
    let text: String
    @ScaledMetric(relativeTo: .subheadline) private var readable = 74.0

    var body: some View {
        CutText(least: readable) { Text(text).font(.subheadline.weight(.medium)) }
    }

    private struct CutText: Layout {
        let least: Double

        func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
            let whole = subviews[0].sizeThatFits(.unspecified)
            let width = proposal.width.map { $0 > 0 ? $0 : least } ?? .infinity
            return CGSize(width: min(whole.width, width), height: whole.height)
        }

        func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
            subviews[0].place(at: bounds.origin, proposal: ProposedViewSize(bounds.size))
        }
    }
}

private struct BoxButton: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.opacity(configuration.isPressed ? 0.6 : 1)
    }
}

extension SessionList.GroupRow {
    /// "example/shop · Working: 2 sessions", and what the desktop has in a tooltip.
    func spoken(_ name: String) -> String {
        var texts = [counted(count, "session", "sessions")]
        if needsInput > 0 { texts.append(counted(needsInput, "needs input", "need input")) }
        if stuck > 0 { texts.append("\(stuck) possibly stuck") }
        return "\(name): \(texts.joined(separator: ", "))"
    }
}

/// A line for each group, and a column for each innermost one. More columns than fit are scrolled to, and the
/// names stay.
private struct CountsTable: View {
    private static let gap = 6.0

    let boxes: CountBoxes
    let groups: [SessionCounts.Named]
    let width: Double
    // The names and the numbers are apart, so all lines have one height.
    @ScaledMetric(relativeTo: .headline) private var line = 40.0
    @ScaledMetric(relativeTo: .caption2) private var forTwoLines = 30.0
    @ScaledMetric(relativeTo: .caption) private var forIcon = 14.0

    var body: some View {
        let columns = boxes.counts.columns
        let forNames = min(width * 0.4, 220)
        let room = max(0, width - forNames - Self.gap)
        let marks = columns.map(boxes.mark)
        let heading = forTwoLines + (marks.contains { $0 != nil } ? forIcon : 0)
        let each = max(56, (room + Self.gap) / Double(max(1, columns.count)) - Self.gap)
        HStack(alignment: .top, spacing: Self.gap) {
            VStack(spacing: Self.gap) {
                Color.clear.frame(height: heading)
                ForEach(groups, id: \.row?.path) { group in
                    if let row = group.row { boxes.name(row, lines: 1).frame(height: line) }
                }
            }
            .frame(width: forNames)
            ScrollView(.horizontal) {
                VStack(spacing: Self.gap) {
                    HStack(spacing: Self.gap) {
                        ForEach(Array(zip(columns, marks)), id: \.0.path) { column, mark in
                            // Beside the name it would take a good part of a narrow column.
                            VStack(spacing: 2) {
                                if let mark { MarkPicture(mark: mark, row: column, size: 12) }
                                Text(column.label)
                                    .font(.caption2)
                                    .foregroundStyle(.secondary)
                                    .lineLimit(2)
                                    .multilineTextAlignment(.center)
                            }
                            .frame(width: each, height: heading, alignment: .bottom)
                        }
                    }
                    // Each number says its column.
                    .accessibilityHidden(true)
                    ForEach(groups, id: \.row?.path) { group in
                        HStack(spacing: Self.gap) {
                            ForEach(columns, id: \.path) { column in
                                Group {
                                    if let row = group.boxes.first(where: { column.isSame($0) }) {
                                        boxes.cell(row)
                                    } else {
                                        Circle().fill(.tertiary).frame(width: 4, height: 4).accessibilityHidden(true)
                                    }
                                }
                                .frame(width: each, height: line)
                            }
                        }
                    }
                }
            }
            .scrollBounceBehavior(.basedOnSize, axes: .horizontal)
        }
    }
}

extension SessionList.GroupRow {
    /// In another group. By the end of the path, which has the exact letters of the value.
    fileprivate func isSame(_ other: Self) -> Bool { other.path.hasSuffix("/" + path) }
}

/// As wide as each other, over the whole width. They are in one line for as long as the names can be read there, if
/// need be cut. Otherwise they are on as many as they need with whole names: the widest one decides how many fit
/// beside each other, up to a width at which a long name is cut.
private struct EvenBoxes: Layout {
    let least: Double
    let most: Double
    var gap = 8.0

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? 320
        return CGSize(width: width, height: placed(subviews, width: width).last?.maxY ?? 0)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (one, place) in zip(subviews, placed(subviews, width: bounds.width)) {
            one.place(
                at: CGPoint(x: bounds.minX + place.minX, y: bounds.minY + place.minY),
                proposal: ProposedViewSize(place.size))
        }
    }

    private func placed(_ subviews: Subviews, width: Double) -> [CGRect] {
        func needed(_ proposal: ProposedViewSize) -> Double {
            if least == most { return least }
            let widest = subviews.map { Double($0.sizeThatFits(proposal).width) }.max() ?? 0
            return min(max(widest.rounded(.up), least), most)
        }
        // Nothing is offered, so each says the least that it needs.
        let cut = needed(ProposedViewSize(width: 0, height: nil))
        var places: [CGRect] = []
        var top = 0.0
        for count in boxesInLines(
            subviews.count, least: needed(.unspecified), cut: cut, width: width, gap: gap) {
            let each = max(0, (width - gap * Double(count - 1)) / Double(count))
            let line = subviews[places.count..<(places.count + count)]
            let height = line.map { Double($0.sizeThatFits(ProposedViewSize(width: each, height: nil)).height) }.max() ?? 0
            for at in 0..<count {
                places.append(CGRect(x: Double(at) * (each + gap), y: top, width: each, height: height))
            }
            top += height + gap
        }
        return places
    }
}

/// The color of a group, for its dot and for its box. Those of the states, the statuses and my categories are the
/// ones that they have everywhere. Another group has one by its name, as a project has in the picture of a
/// notification: always the same, on every device.
private struct Tint {
    /// Of a group whose color is no tone of the app.
    let own: RGB?
    let mark: Color
    let fill: Color
    let ink: Color

    init(_ row: SessionList.GroupRow) {
        let own: RGB? =
            switch row.level {
            case .category: RGB(text: row.color)
            case .project, .machine, .account, .agent:
                row.value.isEmpty ? nil : RGB(text: ProjectSign.color(of: row.value))
            case .status, .attention: nil
            }
        self.own = own
        if let own {
            let (white, black) = (RGB(0xFFFFFF), RGB(0))
            // These are dark enough for white letters, so a dark screen needs them lighter.
            mark = Color(light: Color(own), dark: Color(own.mixed(with: white, by: 0.35)))
            fill = Color(
                light: Color(own).opacity(Self.share(isDark: false)), dark: Color(own).opacity(Self.share(isDark: true)))
            ink = Color(
                light: Color(own.mixed(with: black, by: 0.35)), dark: Color(own.mixed(with: white, by: 0.7)))
            return
        }
        let tone: Tone =
            switch row.level {
            case _ where row.path.isEmpty: .neutral
            // One that is out of my way has the name of its level, which is no status.
            case .status: Tone(StatusKind(rawValue: row.value) ?? .unknown)
            default: .neutral
            }
        (mark, fill, ink) = (tone.mark, tone.fill, tone.ink)
    }

    /// How much of a box is its own color.
    static func share(isDark: Bool) -> Double { isDark ? 0.4 : 0.14 }
}
