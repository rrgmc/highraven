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
import com.rangelreale.highraven.meaning.GroupLevel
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

    override fun newSettings(): JsonObject = SessionListSettings().toJson()

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { SessionListSettings.fromJson(shown.settings) }
        KeepArchived(settings)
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
        KeepArchived(settings)
        SessionsForm(form.state, settings) { how -> form.onChange { how(SessionListSettings.fromJson(it)).toJson() } }
    }

    @Composable
    private fun KeepArchived(settings: SessionListSettings) {
        if (settings.archived) LaunchedEffect(board) { board.keepArchived() }
    }
}

/** Those that these settings can show: the archived ones too, once they are there. */
internal fun BoardState.sessionsFor(settings: SessionListSettings): List<Session> =
    if (settings.archived) data.sessions + data.archived.orEmpty() else data.sessions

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
            GroupLevels(settings.group) { depth, level -> onChange { it.copy(group = withLevel(it.group, depth, level)) } }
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
            }
            SwitchRow(stringResource(R.string.form_needs_input_first), settings.needsInputFirst) { isOn ->
                onChange { it.copy(needsInputFirst = isOn) }
            }
            val inAll = LocalSymbolLook.current
            SymbolRow(R.string.form_state_as, R.string.form_as_circle, inAll.state, settings.symbols.state) { choice ->
                onChange { it.copy(symbols = it.symbols.copy(state = choice)) }
            }
            SymbolRow(R.string.form_status_as, R.string.form_as_square, inAll.status, settings.symbols.status) { choice ->
                onChange { it.copy(symbols = it.symbols.copy(status = choice)) }
            }
            SwitchRow(stringResource(R.string.form_tasks), settings.tasks) { isOn -> onChange { it.copy(tasks = isOn) } }
            SwitchRow(stringResource(R.string.form_summaries), settings.summaries) { isOn -> onChange { it.copy(summaries = isOn) } }
            SwitchRow(stringResource(R.string.form_repositories), settings.repositories) { isOn -> onChange { it.copy(repositories = isOn) } }
            SwitchRow(stringResource(R.string.form_pulls), settings.pulls) { isOn -> onChange { it.copy(pulls = isOn) } }
            SwitchRow(stringResource(R.string.form_context), settings.context) { isOn -> onChange { it.copy(context = isOn) } }
            SwitchRow(stringResource(R.string.form_times), settings.times) { isOn -> onChange { it.copy(times = isOn) } }
        }
    }
    FormTabs(filters + view, Modifier.weight(1f))
    WhatShows(state, settings)
}

/** As in the whole app, as a label, or as a symbol. */
@Composable
private fun SymbolRow(
    @StringRes title: Int,
    @StringRes symbol: Int,
    isSymbolInAll: Boolean,
    chosen: Boolean?,
    onChoose: (Boolean?) -> Unit,
) {
    @Composable
    fun nameOf(isSymbol: Boolean) = stringResource(if (isSymbol) symbol else R.string.form_as_label)
    ChoiceRow(
        stringResource(title),
        listOf(null, false, true),
        chosen,
        { if (it == null) stringResource(R.string.form_as_in_app, nameOf(isSymbolInAll)) else nameOf(it) },
        onChoose = onChoose,
    )
}

/** What came of it, while the list itself is behind the form. */
@Composable
private fun WhatShows(state: BoardState, settings: SessionListSettings) {
    val now = momentOf(state)
    val count = remember(state.data, settings, now) {
        sessionListOf(state.sessionsFor(settings), state.data.categories, settings.copy(group = emptyList()), now).count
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
private fun GroupLevels(group: List<GroupLevel>, onChoose: (depth: Int, GroupLevel?) -> Unit) {
    for (depth in 0..minOf(group.size, GroupLevel.entries.lastIndex)) {
        ChoiceRow(
            if (depth == 0) stringResource(R.string.form_group) else stringResource(R.string.form_group_level, depth + 1),
            listOf<GroupLevel?>(null) + levelsAt(group, depth),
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
    GroupLevel.State -> R.string.field_state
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
private fun directionOf(order: SessionOrder, reversed: Boolean): Int = when (order) {
    SessionOrder.Title -> if (reversed) R.string.direction_z_to_a else R.string.direction_a_to_z
    else -> if (reversed) R.string.direction_oldest else R.string.direction_newest
}
