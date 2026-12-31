package com.rangelreale.highraven.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.FinishedPlace
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.GroupPlace
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionOrder
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.archivedChoice
import com.rangelreale.highraven.meaning.levelsAt
import com.rangelreale.highraven.meaning.sessionListOf
import com.rangelreale.highraven.meaning.withArchived
import com.rangelreale.highraven.meaning.withLevel
import com.rangelreale.highraven.meaning.withoutFilter
import kotlinx.serialization.json.JsonObject

/** The sessions, in groups: the desktop's session list. */
internal class SessionsType(private val board: Board) : ViewType {
    override val id = View.SESSIONS
    override val label = R.string.type_sessions
    override val about = R.string.type_sessions_about
    override val formTitle = R.string.form_sessions

    override fun newSettings(): JsonObject = SessionListSettings.ofNewView().toJson()

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { SessionListSettings.fromJson(shown.settings) }
        KeepArchived(board, settings)
        SessionsView(
            shown.state,
            settings,
            shown.search,
            shown.onOpen,
            onChange = { how -> shown.onChange { how(SessionListSettings.fromJson(it)).toJson() } },
            onEdit = shown.onEdit,
        )
    }

    @Composable
    override fun Form(form: ShownForm) {
        val settings = remember(form.settings) { SessionListSettings.fromJson(form.settings) }
        KeepArchived(board, settings)
        SessionsForm(form.state, settings) { how -> form.onChange { how(SessionListSettings.fromJson(it)).toJson() } }
    }

    override val menuChoice = R.string.layout_choose

    @Composable
    override fun MenuChoice(settings: JsonObject, onChange: ((JsonObject) -> JsonObject) -> Unit, onDismiss: () -> Unit) =
        LayoutDialog(SessionListSettings.fromJson(settings).layout, onDismiss) { id ->
            onChange { SessionListSettings.fromJson(it).copy(layout = id).toJson() }
            onDismiss()
        }

}

/** The archived sessions are asked for only while a view that shows them is on the screen. */
@Composable
internal fun KeepArchived(board: Board, settings: SessionListSettings) {
    if (settings.archived) LaunchedEffect(board) { board.keepArchived() }
}

/** Those that these settings can show: the archived ones too, once they are there. With [inside], only those of that group. */
internal fun BoardState.sessionsFor(settings: SessionListSettings, inside: GroupPlace? = null): List<Session> {
    val sessions = if (settings.archived) data.sessions + data.archived.orEmpty() else data.sessions
    return if (inside == null) sessions else sessions.filter { inside.holds(it) }
}

/** The desktop's "Filter and groups", with its names, choices and defaults. */
@Composable
private fun SessionsForm(
    state: BoardState,
    settings: SessionListSettings,
    onChange: ((SessionListSettings) -> SessionListSettings) -> Unit,
) = Column(Modifier.fillMaxSize()) {
    val filters = filterTabs(
        state,
        settings.filter,
        { how -> onChange { it.copy(filter = how(it.filter)) } },
        archived = settings.archivedChoice,
        onArchived = { onChange { it.withArchived(it.archivedChoice.next) } },
        onClear = { onChange { it.withoutFilter() } },
    )
    val view = FormTab(R.string.form_view) {
        Column {
            GroupLevels(settings.group, state.data.attention.levels.isNotEmpty()) { depth, level -> onChange { it.copy(group = withLevel(it.group, depth, level)) } }
            SwitchRow(stringResource(R.string.form_group_icons), settings.groupIcons, stringResource(R.string.form_group_icons_hint)) { isOn ->
                onChange { it.copy(groupIcons = isOn) }
            }
            ChoiceRow(stringResource(R.string.form_order), SessionOrder.entries, settings.order, { stringResource(nameOf(it)) }) { order ->
                onChange { it.copy(order = order) }
            }
            if (settings.order.canReverse) {
                ChoiceRow(
                    stringResource(R.string.form_direction),
                    listOf(false, true),
                    settings.reversed,
                    { stringResource(directionOf(settings.order, it)) },
                ) { reversed -> onChange { it.copy(reversed = reversed) } }
            } else {
                ChoiceRow(stringResource(R.string.form_then_by), SessionOrder.seconds, settings.thenBy, { stringResource(nameOf(it)) }) { order ->
                    onChange { it.copy(thenBy = order) }
                }
                ChoiceRow(
                    stringResource(R.string.form_direction),
                    listOf(false, true),
                    settings.thenReversed,
                    { stringResource(directionOf(settings.thenBy, it)) },
                ) { reversed -> onChange { it.copy(thenReversed = reversed) } }
            }
            if (settings.order == SessionOrder.Status) {
                ChoiceRow(stringResource(R.string.form_finished), FinishedPlace.entries, settings.finished, { stringResource(nameOf(it)) }) { place ->
                    onChange { it.copy(finished = place) }
                }
            }
            SwitchRow(stringResource(R.string.form_needs_input_first), settings.needsInputFirst) { isOn ->
                onChange { it.copy(needsInputFirst = isOn) }
            }
            SwitchRow(stringResource(R.string.form_favorites_first), settings.favoritesFirst) { isOn ->
                onChange { it.copy(favoritesFirst = isOn) }
            }
            SwitchRow(stringResource(R.string.form_held_last), settings.heldLast) { isOn ->
                onChange { it.copy(heldLast = isOn) }
            }
            LayoutChoice(settings.layout) { id -> onChange { it.copy(layout = id) } }
        }
    }
    FormTabs(filters + view, Modifier.weight(1f))
    WhatShows(state, settings)
}

/** What came of it, while the list itself is behind the form. */
@Composable
internal fun WhatShows(state: BoardState, settings: SessionListSettings) {
    val now = momentOf(state)
    val count = remember(state.data, settings, now) {
        sessionListOf(state.sessionsFor(settings), state.data.categories, settings.copy(group = emptyList()), now, attention = state.data.attention).count
    }
    Surface(color = MaterialTheme.colorScheme.surfaceContainer, modifier = Modifier.fillMaxWidth()) {
        Text(
            pluralStringResource(R.plurals.form_shows, count, count),
            Modifier.padding(horizontal = 24.dp, vertical = 12.dp).semantics { liveRegion = LiveRegionMode.Polite },
            style = MaterialTheme.typography.titleSmall,
        )
    }
}

/** A row for each level, and one more for the next. */
@Composable
internal fun GroupLevels(group: List<GroupLevel>, hasAttention: Boolean, onChoose: (depth: Int, GroupLevel?) -> Unit) {
    for (depth in 0..minOf(group.size, levelsAt(group, 0, hasAttention).lastIndex)) {
        ChoiceRow(
            if (depth == 0) stringResource(R.string.form_group) else stringResource(R.string.form_group_level, depth + 1),
            listOf<GroupLevel?>(null) + levelsAt(group, depth, hasAttention),
            group.getOrNull(depth),
            { level ->
                when {
                    level != null && depth > 0 -> stringResource(R.string.form_group_then, stringResource(nameOf(level)))
                    level != null -> stringResource(nameOf(level))
                    depth > 0 -> stringResource(R.string.form_no_subgroups)
                    else -> stringResource(R.string.form_no_groups)
                }
            },
        ) { onChoose(depth, it) }
    }
}

@StringRes
private fun nameOf(level: GroupLevel): Int = when (level) {
    GroupLevel.Category -> R.string.field_category
    GroupLevel.Project -> R.string.field_project
    GroupLevel.Machine -> R.string.field_machine
    GroupLevel.Account -> R.string.field_account
    GroupLevel.Status -> R.string.field_status
    GroupLevel.Attention -> R.string.field_attention
    GroupLevel.Agent -> R.string.field_agent
}

@StringRes
private fun nameOf(order: SessionOrder): Int = when (order) {
    SessionOrder.Status -> R.string.order_status
    SessionOrder.Finish -> R.string.order_finish
    SessionOrder.LastActivity -> R.string.order_last_activity
    SessionOrder.Start -> R.string.order_start
    SessionOrder.Title -> R.string.order_title
}

@StringRes
private fun nameOf(place: FinishedPlace): Int = when (place) {
    FinishedPlace.ByStatus -> R.string.finished_by_status
    FinishedPlace.First -> R.string.finished_first
    FinishedPlace.Last -> R.string.finished_last
}

@StringRes
private fun directionOf(order: SessionOrder, reversed: Boolean): Int = when (order) {
    SessionOrder.Title -> if (reversed) R.string.direction_z_to_a else R.string.direction_a_to_z
    else -> if (reversed) R.string.direction_oldest else R.string.direction_newest
}
