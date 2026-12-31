package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.tooling.preview.PreviewParameter
import androidx.compose.ui.tooling.preview.PreviewParameterProvider
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.busy
import com.rangelreale.highraven.meaning.GroupPlace
import com.rangelreale.highraven.meaning.ListLook
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionList
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.areSeveral
import com.rangelreale.highraven.meaning.grounds
import com.rangelreale.highraven.meaning.missingFrom
import com.rangelreale.highraven.meaning.sessionListOf

/** One view of the sessions, or with [inside] those of one group. */
@Composable
internal fun SessionsView(
    state: BoardState,
    settings: SessionListSettings,
    search: SessionSearch,
    onOpen: (Session) -> Unit,
    onChange: ((SessionListSettings) -> SessionListSettings) -> Unit,
    onEdit: () -> Unit,
    look: SessionLook = LocalLayouts.current.all.used(settings.layout).look,
    rows: RowsLook = LocalLayouts.current.all.rows,
    inside: GroupPlace? = null,
) {
    val now = momentOf(state)
    // The minute that goes by moves a session too: a filter can have an age, and an order the time left.
    val newest = remember(state.data, settings, search, now, inside) {
        sessionListOf(state.sessionsFor(settings, inside), state.data.categories, settings, now, search, state.data.attention, state.data.looks)
    }
    val list = rememberLazyListState()
    val isTouched = remember { mutableStateOf(false) }
    val shown = heldWhile(isTouched.value || list.isScrollInProgress, newest)
    val rowLook = remember(look, rows, settings.group, state.data.accounts) { ListLook(look, rows, settings.group, areSeveral(state.data.accounts)) }
    val forNumbers = widestNumbers(remember(shown.rows) { shown.rows.filterIsInstance<SessionList.SessionRow>().map { it.session } }, look, now)
    val grounds = remember(shown.rows, rows, settings.order) { shown.rows.grounds(rows, settings.order) }

    fun foldAll(isFolded: Boolean) {
        val all = sessionListOf(state.sessionsFor(settings, inside), state.data.categories, settings.copy(collapsed = emptyList()), now, attention = state.data.attention)
        val paths = all.rows.filterIsInstance<SessionList.GroupRow>().map { it.path }
        onChange { it.withAllCollapsed(if (isFolded) paths else emptyList()) }
    }
    if (shown.rows.isEmpty()) {
        NothingInView(state, settings, search, onEdit)
        return
    }
    LazyColumn(Modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
        item("top") { if (isWithoutArchived(state, settings)) ArchivedMissing() else Spacer(Modifier.height(1.dp)) }
        items(shown.rows, { keyOf(it) }, { it::class }) { row ->
            Column(Modifier.animateItem().padding(start = INDENT * row.depth)) {
                when (row) {
                    is SessionList.GroupRow -> GroupHeader(
                        row,
                        settings.groupIcons,
                        onFold = { onChange { it.withCollapsed(row.path, !row.isCollapsed) } },
                        onPin = { onChange { it.withPinned(row.path, !row.isPinned) } },
                        onFoldAll = ::foldAll,
                    )
                    is SessionList.SessionRow -> {
                        val ground = grounds[row.session.id]
                        val fades = ground?.isLatest == true && rows.highlight == RowsLook.Highlighted.Fades
                        val highlight = if (fades) fadingHighlight(row.session.lastEventAt, now.takeUnless { state.isLive }) else null
                        SessionRow(
                            row.session, rowLook, now, { onOpen(row.session) },
                            ground = ground,
                            notice = state.notices.of(row.session.id, now),
                            highlight = { highlight?.value ?: 1f },
                            forNumbers = forNumbers,
                        )
                    }
                }
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            }
        }
    }
}

/** The groups already say where a row is, so on a phone they take little of its width. */
private val INDENT = 6.dp

/** A session's ID can be any text, so also what a group has. */
private fun keyOf(row: SessionList.Row) = when (row) {
    is SessionList.GroupRow -> "g:" + row.key
    is SessionList.SessionRow -> "s:" + row.key
}

/** A long press has what the desktop has in a group's menu. */
@Composable
private fun GroupHeader(row: SessionList.GroupRow, hasIcon: Boolean, onFold: () -> Unit, onPin: () -> Unit, onFoldAll: (Boolean) -> Unit) = Box {
    var isOpen by remember { mutableStateOf(false) }
    FoldRow(!row.isCollapsed, onFold, Modifier.headingBand(), onMore = { isOpen = true }) { GroupTitle(row, hasIcon) }
    DropdownMenu(isOpen, { isOpen = false }) {
        @Composable
        fun Item(text: Int, act: () -> Unit) = DropdownMenuItem(
            { Text(stringResource(text)) },
            onClick = {
                isOpen = false
                act()
            },
        )
        Item(if (row.isPinned) R.string.group_unpin else R.string.group_pin, onPin)
        Item(R.string.group_fold_all) { onFoldAll(true) }
        Item(R.string.group_unfold_all) { onFoldAll(false) }
    }
}

@Composable
private fun RowScope.GroupTitle(row: SessionList.GroupRow, hasIcon: Boolean) {
    val count = pluralStringResource(R.plurals.sessions, row.count, row.count)
    colorFrom(row.color)?.let { Dot(it) }
    // A level of attention always has its icon, and what has a pill only that of the settings.
    if (row.icon.isNotEmpty()) ChoiceIcon(row.icon, MaterialTheme.colorScheme.onSurfaceVariant, size = 16.sp)
    val field = Field.of(row.level)
    if (hasIcon && field != null && row.value.isNotEmpty()) {
        val ground = headingBandColor().compositeOver(MaterialTheme.colorScheme.surface)
        FieldIcon(field, row.value, LocalPillLooks.current.of(field.wire, row.value), 16.sp, ground)
    }
    if (row.isPinned) {
        Icon(
            painterResource(R.drawable.ic_pin),
            stringResource(R.string.group_pinned),
            Modifier.size(18.dp),
            tint = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
    Text(
        row.label,
        Modifier.weight(1f).semantics { contentDescription = row.fullName },
        style = MaterialTheme.typography.titleMedium,
        maxLines = 2,
        overflow = TextOverflow.Ellipsis,
    )
    Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (row.needsInput > 0) {
            Badge(
                pluralStringResource(R.plurals.need_input, row.needsInput, row.needsInput),
                Tone.Attention,
                // Pale while all of them are guesses.
                form = if (row.surelyNeedsMe > 0) BadgeForm.Solid else BadgeForm.Filled,
            )
        }
        if (row.stuck > 0) Badge(stringResource(R.string.possibly_stuck, row.stuck), Tone.Neutral)
    }
    Text(
        "${row.count}",
        Modifier.semantics { contentDescription = count },
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.titleMedium,
    )
}

internal fun isWithoutArchived(state: BoardState, settings: SessionListSettings) = settings.archived && state.data.archived == null

@Composable
internal fun ArchivedMissing() = SmallText(
    stringResource(R.string.view_no_archived),
    Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
    maxLines = Int.MAX_VALUE,
)

@Composable
internal fun NothingInView(state: BoardState, settings: SessionListSettings, search: SessionSearch, onEdit: () -> Unit) {
    val hasAny = state.sessionsFor(settings).isNotEmpty()
    val (title, text) = when {
        !hasAny -> R.string.view_empty to R.string.view_empty_text
        !search.isEmpty -> R.string.search_nothing to R.string.search_nothing_views
        else -> R.string.view_empty to R.string.view_empty_filter
    }
    // Categories go by name, and another collector can have others.
    val missing = state.data.categories.missingFrom(settings.filter)
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), Arrangement.spacedBy(4.dp)) {
        Text(stringResource(title, search.text), style = MaterialTheme.typography.titleLarge)
        val quiet = MaterialTheme.colorScheme.onSurfaceVariant
        Text(stringResource(text), color = quiet, style = MaterialTheme.typography.bodyMedium)
        if (missing.isNotEmpty() && hasAny) {
            Text(
                pluralStringResource(R.plurals.view_no_category, missing.size, state.collector?.name.orEmpty(), missing.joinToString("”, “")),
                color = quiet,
                style = MaterialTheme.typography.bodyMedium,
            )
        }
        if (isWithoutArchived(state, settings)) Text(stringResource(R.string.view_no_archived), color = quiet, style = MaterialTheme.typography.bodyMedium)
        if (hasAny && search.isEmpty) QuietButton(stringResource(R.string.view_change_filter), onEdit)
    }
}

/** The built-in session layouts on a busy day, and one with the choices that they and the rows at first leave alone. */
internal class SampleLayouts : PreviewParameterProvider<ListLook> {
    override val values = SessionLayouts().all.map { ListLook(it.look) }.asSequence() + ListLook(
        SessionLook(
            project = SessionLook.Field.Icon,
            account = SessionLook.Field.Icon,
            agent = SessionLook.Field.Name,
            machine = SessionLook.Field.Icon,
            pulls = SessionLook.Pulls.Problems,
        ),
        RowsLook(RowsLook.Highlighted.Stays, RowsLook.Spacing.Wide, stripes = true),
    )
}

@Preview(heightDp = 1600)
@Composable
internal fun LayoutPreview(@PreviewParameter(SampleLayouts::class) list: ListLook) {
    CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
        HighRavenTheme {
            Surface { SessionsView(SampleBoard.busy, SessionListSettings(), SessionSearch(), {}, {}, {}, list.look, list.rows) }
        }
    }
}
