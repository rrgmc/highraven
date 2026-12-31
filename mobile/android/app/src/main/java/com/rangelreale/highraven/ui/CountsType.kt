package com.rangelreale.highraven.ui

import androidx.activity.compose.BackHandler
import androidx.annotation.StringRes
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.Hyphens
import androidx.compose.ui.text.style.LineBreak
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.coerceAtLeast
import androidx.compose.ui.unit.coerceAtMost
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.CountsView
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.GroupPlace
import com.rangelreale.highraven.meaning.SessionCounts
import com.rangelreale.highraven.meaning.SessionCountsSettings
import com.rangelreale.highraven.meaning.SessionList
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.archivedChoice
import com.rangelreale.highraven.meaning.boxesInLines
import com.rangelreale.highraven.meaning.named
import com.rangelreale.highraven.meaning.sessionCountsOf
import com.rangelreale.highraven.meaning.withArchived
import com.rangelreale.highraven.meaning.withLevel
import com.rangelreale.highraven.meaning.withoutFilter
import com.rangelreale.highraven.notices.ProjectSign
import kotlinx.serialization.json.JsonObject

/** How many sessions each group has, as colored boxes: the desktop's Session counts. A tap on one lists its sessions. */
internal class CountsType(private val board: Board) : ViewType {
    override val id = View.COUNTS
    override val label = R.string.type_counts
    override val about = R.string.type_counts_about
    override val formTitle = R.string.form_sessions

    override fun newSettings(): JsonObject = SessionCountsSettings().toJson()

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { SessionCountsSettings.fromJson(shown.settings) }
        KeepArchived(board, settings.asList)
        // Both together: the name stays when the last session has left the group. With other groups there is no such one.
        var opened by rememberSaveable(settings.group.joinToString { it.wire }) { mutableStateOf<Pair<String, String>?>(null) }
        // Below the list too, so that the counts are where they were.
        val place = rememberLazyListState()
        val (path, name) = opened ?: run {
            CountsBoard(shown, settings, place) { path, name -> opened = path to name }
            return
        }
        BackHandler { opened = null }
        Column(Modifier.fillMaxSize()) {
            GroupBar(name) { opened = null }
            SessionsOfGroup(shown, settings, GroupPlace(settings.group, path))
        }
    }

    @Composable
    override fun Form(form: ShownForm) {
        val settings = remember(form.settings) { SessionCountsSettings.fromJson(form.settings) }
        KeepArchived(board, settings.asList)
        CountsForm(form.state, settings) { how -> form.onChange { how(SessionCountsSettings.fromJson(it)).toJson() } }
    }
}

/** What the list below is of, and the way back. */
@Composable
private fun GroupBar(name: String, onBack: () -> Unit) = Row(
    Modifier
        .fillMaxWidth()
        .headingBand()
        .clickable(onClickLabel = stringResource(R.string.counts_back), role = Role.Button, onClick = onBack)
        .heightIn(min = 48.dp)
        .padding(horizontal = 12.dp, vertical = 8.dp),
    Arrangement.spacedBy(12.dp),
    Alignment.CenterVertically,
) {
    Icon(painterResource(R.drawable.ic_back), contentDescription = null, tint = MaterialTheme.colorScheme.onSurfaceVariant)
    Text(name, Modifier.weight(1f).semantics { heading() }, style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
}

@Composable
private fun SessionsOfGroup(shown: ShownView, settings: SessionCountsSettings, inside: GroupPlace) {
    // What is folded here is not kept: it is a look into a group, and no view of its own.
    var list by remember(settings, inside) { mutableStateOf(settings.asList.copy(group = inside.inner)) }
    if (shown.state.sessionsFor(list, inside).isEmpty()) {
        Column(Modifier.padding(16.dp), Arrangement.spacedBy(4.dp)) {
            Text(stringResource(R.string.counts_nothing), style = MaterialTheme.typography.titleLarge)
            SmallText(stringResource(R.string.counts_nothing_text), maxLines = Int.MAX_VALUE)
        }
        return
    }
    SessionsView(shown.state, list, shown.search, shown.onOpen, onChange = { how -> list = how(list) }, onEdit = shown.onEdit, inside = inside)
}

@Composable
private fun CountsBoard(
    shown: ShownView,
    settings: SessionCountsSettings,
    place: LazyListState,
    onOpen: (path: String, name: String) -> Unit,
) {
    val state = shown.state
    val now = momentOf(state)
    // The minute that goes by can move a session too, as a filter can have an age.
    val newest = remember(state.data, settings, shown.search, now) {
        sessionCountsOf(state.sessionsFor(settings.asList), state.data.categories, settings, now, shown.search, state.data.attention, state.data.looks)
    }
    val isTouched = remember { mutableStateOf(false) }
    val counts = heldWhile(isTouched.value || place.isScrollInProgress, newest)
    if (counts.count == 0) {
        NothingInView(state, settings.asList, shown.search, shown.onEdit)
        return
    }
    val parts = remember(counts, settings.group) { counts.parts(settings.group) }
    val boxes = Boxes(counts, settings, onOpen)
    LazyColumn(
        Modifier.fillMaxSize().watchTouch(isTouched),
        place,
        PaddingValues(start = 16.dp, end = 16.dp, top = 12.dp, bottom = 16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        if (isWithoutArchived(state, settings.asList)) item("archived") { ArchivedMissing() }
        for ((at, part) in parts.withIndex()) {
            when (part) {
                is SessionCounts.Heading -> item("h:" + part.row.path) { boxes.Heading(part.row) }
                is SessionCounts.Block -> when (settings.view) {
                    CountsView.Boxes, CountsView.Lines -> items(part.groups, { "g:" + it.row?.path }) { boxes.Group(it) }
                    CountsView.Cards -> item("cards:$at") { boxes.Cards(part.groups) }
                    CountsView.Table -> item("table:$at") { if (part.groups.first().row == null) boxes.Group(part.groups.first()) else boxes.Table(part.groups) }
                }
            }
        }
    }
}

/** What the views have in common. */
private class Boxes(
    private val counts: SessionCounts,
    private val settings: SessionCountsSettings,
    private val onOpen: (path: String, name: String) -> Unit,
) {
    @Composable
    private fun Modifier.opens(row: SessionList.GroupRow, isHeading: Boolean = false): Modifier {
        val name = counts.nameOf(row)
        val count = pluralStringResource(R.plurals.sessions, row.count, row.count)
        val needs = if (row.needsInput > 0) ", " + pluralStringResource(R.plurals.need_input, row.needsInput, row.needsInput) else ""
        val stuck = if (row.stuck > 0) ", " + stringResource(R.string.possibly_stuck, row.stuck) else ""
        val spoken = stringResource(R.string.counts_spoken, counts.fullNameOf(row), count + needs + stuck)
        return clickable(onClickLabel = stringResource(R.string.counts_open), role = Role.Button) { onOpen(row.path, name) }
            .semantics(mergeDescendants = true) {
                contentDescription = spoken
                if (isHeading) heading()
            }
    }

    /** Of a group with others in it. */
    @Composable
    fun Heading(row: SessionList.GroupRow) = Name(row, Modifier.padding(start = 8.dp * row.depth).clip(SHAPE).headingBand().padding(horizontal = 8.dp))

    @Composable
    fun Name(row: SessionList.GroupRow, modifier: Modifier = Modifier) = Row(
        modifier.opens(row, isHeading = true).fillMaxWidth().heightIn(min = 40.dp),
        Arrangement.spacedBy(8.dp),
        Alignment.CenterVertically,
    ) {
        Dot(tintOf(row).mark)
        Mark(row, 16.sp)
        Text(row.label, Modifier.weight(1f, fill = false), style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
        Text("${row.count}", color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.titleMedium)
    }

    @Composable
    fun Group(group: SessionCounts.Named, modifier: Modifier = Modifier) = Column(modifier, Arrangement.spacedBy(4.dp)) {
        if (group.row != null) Name(group.row)
        val isSmall = settings.view == CountsView.Lines
        EvenBoxes(if (isSmall) 72.dp else 64.dp, cutBy = cutBy(group.boxes)) { for (box in group.boxes) if (isSmall) SmallBox(box) else LargeBox(box) }
    }

    /** How much narrower each box can be, in pixels, with about 8 letters of its name. */
    @Composable
    private fun cutBy(boxes: List<SessionList.GroupRow>): List<Int> {
        val measurer = rememberTextMeasurer()
        val style = MaterialTheme.typography.labelLarge
        return remember(boxes.map { it.label }, measurer, style) {
            fun widthOf(text: String) = measurer.measure(text, style, softWrap = false, maxLines = 1).size.width
            val readable = widthOf(LETTERS) * 8 / LETTERS.length + widthOf("…")
            boxes.map { (widthOf(it.label) - readable).coerceAtLeast(0) }
        }
    }

    /** Side by side where the window has room for more than one. */
    @Composable
    fun Cards(groups: List<SessionCounts.Named>) = EvenBoxes(CARD, 12.dp, isLeastEnough = true) {
        for (group in groups) {
            val line = MaterialTheme.colorScheme.outlineVariant
            val card = Modifier.clip(CARD_SHAPE).background(MaterialTheme.colorScheme.surfaceContainerLow).border(1.dp, line, CARD_SHAPE)
            Group(group, card.fillMaxWidth().padding(start = 12.dp, end = 12.dp, top = 4.dp, bottom = 12.dp))
        }
    }

    @Composable
    private fun LargeBox(row: SessionList.GroupRow) {
        val tint = tintOf(row)
        val side = if (settings.centered) Alignment.CenterHorizontally else Alignment.Start
        Column(
            Modifier.clip(SHAPE).background(tint.fill).opens(row).padding(horizontal = 12.dp, vertical = 8.dp),
            horizontalAlignment = side,
        ) {
            Text("${row.count}", color = tint.ink, style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.SemiBold, maxLines = 1)
            BoxLabel(row, tint)
        }
    }

    @Composable
    private fun SmallBox(row: SessionList.GroupRow) {
        val tint = tintOf(row)
        Row(
            Modifier.clip(SHAPE).background(tint.fill).opens(row).heightIn(min = 40.dp).padding(horizontal = 10.dp),
            Arrangement.spacedBy(6.dp, if (settings.centered) Alignment.CenterHorizontally else Alignment.Start),
            Alignment.CenterVertically,
        ) {
            Text("${row.count}", color = tint.ink, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold, maxLines = 1)
            BoxLabel(row, tint)
        }
    }

    @Composable
    private fun BoxLabel(row: SessionList.GroupRow, tint: Tint) = Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Mark(row, 12.sp, tint)
        Text(
            row.label,
            Modifier.weight(1f, fill = false),
            color = tint.ink,
            style = MaterialTheme.typography.labelLarge,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }

    /** The icon of a group, where the settings ask for them and it has one. In a box it has the color of its text. */
    @Composable
    private fun Mark(row: SessionList.GroupRow, size: TextUnit, inBox: Tint? = null) {
        if (!settings.groupIcons) return
        val field = Field.of(row.level)?.takeIf { row.value.isNotEmpty() }
        val id = row.icon.ifEmpty { field?.let { LocalPillLooks.current.of(it.wire, row.value).icon }.orEmpty() }
        val ink = inBox?.ink ?: field?.tint ?: MaterialTheme.colorScheme.onSurfaceVariant
        val place = Modifier.size(with(LocalDensity.current) { size.toDp() })
        val picture = LocalPillLooks.current.imageOf(id)?.let(::pictureOf)
        val chosen = iconLibrary(id.isNotEmpty() && picture == null)?.find(id)
        val surface = MaterialTheme.colorScheme.surface
        if (picture != null) {
            PillPicture(picture, place)
        } else if (chosen != null) {
            PillIcon(chosen, colorOf(chosen, ink, inBox?.fill?.compositeOver(surface) ?: surface), place)
        } else if (field?.hasLogo(row.value) == true) {
            Icon(painterResource(field.iconOf(row.value)), contentDescription = null, place, tint = ink)
        }
    }

    /** A line for each group, and a column for each innermost one. More columns than fit are scrolled to. */
    @Composable
    fun Table(groups: List<SessionCounts.Named>) = BoxWithConstraints(Modifier.fillMaxWidth()) {
        val forNames = (maxWidth * 0.4f).coerceAtMost(200.dp)
        val columns = counts.columns
        val each = ((maxWidth - forNames) / columns.size - CELL_GAP).coerceAtLeast(56.dp)
        // One scroll for all lines, and the names stay.
        val scroll = rememberScrollState()
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            TableLine(forNames, scroll, Alignment.Bottom, name = {}) {
                for (column in columns) {
                    // Each number says its column.
                    Column(Modifier.width(each).clearAndSetSemantics {}, Arrangement.spacedBy(2.dp), Alignment.CenterHorizontally) {
                        // Beside the name it would take half of a narrow column.
                        Mark(column, 12.sp)
                        Text(
                            column.label,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            // A long word is divided where it may be, not at the edge.
                            style = MaterialTheme.typography.labelSmall.copy(hyphens = Hyphens.Auto, lineBreak = LineBreak.Paragraph),
                            textAlign = TextAlign.Center,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }
            }
            for (group in groups) {
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
                TableLine(forNames, scroll, name = { group.row?.let { Name(it) } }) {
                    for (column in columns) {
                        Box(Modifier.width(each).heightIn(min = 40.dp), Alignment.Center) {
                            val row = group.boxes.find { it.value == column.value }
                            if (row == null) {
                                Box(Modifier.size(4.dp).background(MaterialTheme.colorScheme.outline, CircleShape))
                            } else {
                                Cell(row)
                            }
                        }
                    }
                }
            }
        }
    }

    @Composable
    private fun TableLine(
        forNames: Dp,
        scroll: ScrollState,
        side: Alignment.Vertical = Alignment.CenterVertically,
        name: @Composable () -> Unit,
        cells: @Composable () -> Unit,
    ) =
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.width(forNames)) { name() }
            Spacer(Modifier.width(CELL_GAP))
            Row(Modifier.horizontalScroll(scroll), Arrangement.spacedBy(CELL_GAP), side) { cells() }
        }

    @Composable
    private fun Cell(row: SessionList.GroupRow) {
        val tint = tintOf(row)
        Box(
            Modifier.fillMaxWidth().clip(SHAPE).background(tint.fill).opens(row).heightIn(min = 40.dp),
            contentAlignment = Alignment.Center,
        ) {
            Text("${row.count}", color = tint.ink, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold, maxLines = 1)
        }
    }

    private companion object {
        val SHAPE = RoundedCornerShape(8.dp)
        val CARD_SHAPE = RoundedCornerShape(12.dp)
        val CARD = 260.dp
        val CELL_GAP = 6.dp

        /** For how wide one is on average. */
        const val LETTERS = "abcdefghijklmnopqrstuvwxyz"
    }
}

/**
 * As wide as each other, over the whole width, on as many lines as they need. The widest one decides how many fit
 * beside each other, up to a width at which a long name is cut, or only [least] does. All are in one line when they
 * fit there after each was made narrower by its [cutBy], in pixels.
 */
@Composable
private fun EvenBoxes(
    least: Dp,
    gap: Dp = 8.dp,
    isLeastEnough: Boolean = false,
    cutBy: List<Int> = emptyList(),
    content: @Composable () -> Unit,
) =
    Layout(content, Modifier.fillMaxWidth()) { boxes, constraints ->
        val between = gap.roundToPx()
        val room = constraints.maxWidth
        val widths = if (isLeastEnough) emptyList() else boxes.map { it.maxIntrinsicWidth(Constraints.Infinity) }
        val widest = widths.maxOrNull() ?: 0
        val wanted = widest.coerceIn(least.roundToPx(), maxOf(least, 200.dp).roundToPx())
        val cut = widths.zip(cutBy) { width, by -> width - by }.maxOrNull()?.coerceIn(least.roundToPx(), wanted) ?: wanted
        var next = 0
        var bottom = 0
        val placed = boxesInLines(boxes.size, wanted, room, between, cut).flatMap { count ->
            val free = room - between * (count - 1)
            // The last one ends where the line does.
            val edges = List(count) { free * it / count + between * it to free * (it + 1) / count + between * it }
            val line = List(count) { boxes[next++] }
            val height = line.zip(edges).maxOf { (box, edge) -> box.minIntrinsicHeight(edge.second - edge.first) }
            val top = bottom
            bottom += height + between
            line.zip(edges).map { (box, edge) -> Triple(box.measure(Constraints.fixed(edge.second - edge.first, height)), edge.first, top) }
        }
        layout(room, (bottom - between).coerceAtLeast(0)) { for ((box, x, y) in placed) box.placeRelative(x, y) }
    }

/** The color of a group, for its dot and for its box. */
private class Tint(val mark: Color, val fill: Color, val ink: Color)

/**
 * Those of the statuses and my categories are the ones that they have everywhere. Another group has one by
 * its name, as a project has in the picture of a notification: always the same, on every device.
 */
@Composable
private fun tintOf(row: SessionList.GroupRow): Tint {
    val tone = when {
        row.path.isEmpty() -> Tone.Neutral
        // One that is out of my way has the name of its level, which is no status.
        row.level == GroupLevel.Status -> toneOf(named<StatusKind>(row.value) ?: StatusKind.Unknown)
        else -> null
    }
    if (tone != null) return tone.shades.let { Tint(it.mark, it.fill, it.ink) }
    val color = when (row.level) {
        GroupLevel.Category -> colorFrom(row.color)
        GroupLevel.Attention -> null
        else -> row.value.takeIf { it.isNotEmpty() }?.let { colorFrom(ProjectSign.colorOf(it)) }
    } ?: return Tone.Neutral.shades.let { Tint(it.mark, it.fill, it.ink) }
    val isDark = isSystemInDarkTheme()
    val ink = MaterialTheme.colorScheme.onSurface
    return Tint(
        // These are dark enough for white letters, so a dark screen needs them lighter.
        mark = if (isDark) lerp(color, Color.White, 0.35f) else color,
        fill = color.copy(alpha = if (isDark) 0.4f else 0.14f),
        ink = lerp(color, ink, if (isDark) 0.7f else 0.35f),
    )
}

/** The desktop's settings of the counts. */
@Composable
private fun CountsForm(state: BoardState, settings: SessionCountsSettings, onChange: ((SessionCountsSettings) -> SessionCountsSettings) -> Unit) =
    Column(Modifier.fillMaxSize()) {
        val filters = filterTabs(
            state,
            settings.filter,
            { how -> onChange { it.copy(filter = how(it.filter)) } },
            archived = settings.asList.archivedChoice,
            onArchived = { onChange { old -> old.withList(old.asList.let { it.withArchived(it.archivedChoice.next) }) } },
            onClear = { onChange { it.withList(it.asList.withoutFilter()) } },
        )
        val view = FormTab(R.string.form_view) {
            Column {
                GroupLevels(settings.group, state.data.attention.levels.isNotEmpty()) { depth, level -> onChange { it.copy(group = withLevel(it.group, depth, level)) } }
                SwitchRow(stringResource(R.string.form_group_icons), settings.groupIcons, stringResource(R.string.form_counts_icons_hint)) { isOn ->
                    onChange { it.copy(groupIcons = isOn) }
                }
                ChoiceRow(stringResource(R.string.form_show_as), CountsView.entries, settings.view, { stringResource(nameOf(it)) }) { view ->
                    onChange { it.copy(view = view) }
                }
                SwitchRow(stringResource(R.string.form_centered), settings.centered) { isOn -> onChange { it.copy(centered = isOn) } }
            }
        }
        FormTabs(filters + view, Modifier.weight(1f))
        WhatShows(state, settings.asList)
    }

@StringRes
private fun nameOf(view: CountsView): Int = when (view) {
    CountsView.Boxes -> R.string.counts_boxes
    CountsView.Lines -> R.string.counts_lines
    CountsView.Cards -> R.string.counts_cards
    CountsView.Table -> R.string.counts_table
}
