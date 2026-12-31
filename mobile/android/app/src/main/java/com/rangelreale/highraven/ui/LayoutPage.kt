package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.SessionLayout
import com.rangelreale.highraven.meaning.SessionLook

/**
 * What a layout chooses, with the preview at the top while the choices scroll below it. With large text
 * or in a low window it scrolls with them. A built-in one keeps its name.
 */
@Composable
internal fun LayoutChoices(
    layout: SessionLayout,
    /** Of all lists: the preview follows them too. */
    rows: RowsLook,
    modifier: Modifier,
    onLook: ((SessionLook) -> SessionLook) -> Unit,
    onRename: () -> Unit,
) = BoxWithConstraints(modifier.fillMaxSize()) {
    val height = maxHeight
    val hasRoom = height >= ROOM_FOR_BOTH && LocalDensity.current.fontScale <= LARGEST_USUAL
    when {
        hasRoom -> Column(Modifier.fillMaxSize()) {
            Preview(layout.look, rows, height * PART_OF_PREVIEW)
            Reading(Modifier.weight(1f)) { Choices(layout, onLook, onRename) }
        }
        else -> Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
            Preview(layout.look, rows)
            ReadingColumn(Modifier.align(Alignment.CenterHorizontally)) { Choices(layout, onLook, onRename) }
        }
    }
}

/** Below this the choices would have too little room beside the preview: a phone held sideways. */
private val ROOM_FOR_BOTH = 480.dp

/** With larger text, a third of the height holds about one session, and three segments need more than the width. */
private const val LARGEST_USUAL = 1.3f

/** About a third of the whole window. */
private const val PART_OF_PREVIEW = 0.38f

@Composable
private fun Preview(
    look: SessionLook,
    rows: RowsLook,
    /** With a scroll of its own within it. */
    height: Dp? = null,
) = Column(if (height == null) Modifier else Modifier.height(height)) {
    Surface(Modifier.fillMaxWidth(), color = MaterialTheme.colorScheme.surfaceContainer) {
        PreviewTitle(Modifier.padding(horizontal = 16.dp, vertical = 4.dp))
    }
    LayoutRows(look, rows, if (height == null) Modifier else Modifier.weight(1f).verticalScroll(rememberScrollState()))
    HorizontalDivider(color = MaterialTheme.colorScheme.outline)
}

@Composable
private fun Section(title: Int, content: @Composable ColumnScope.() -> Unit) = Column {
    Text(
        stringResource(title),
        Modifier.semantics { heading() },
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.titleSmall,
    )
    content()
}

/** In the groups and with the words of the desktop's dialog, without what does not fit a small screen. */
@Composable
private fun Choices(layout: SessionLayout, onLook: ((SessionLook) -> SessionLook) -> Unit, onRename: () -> Unit) {
    val look = layout.look

    @Composable
    fun <Value> Choice(title: Int, values: List<Pair<Value, Int>>, chosen: Value, isEnabled: Boolean = true, with: SessionLook.(Value) -> SessionLook) =
        ChoiceOf(title, values, chosen, isEnabled) { value -> onLook { it.with(value) } }

    @Composable
    fun Pill(title: Int, chosen: SessionLook.Field, with: SessionLook.(SessionLook.Field) -> SessionLook) =
        PillChoice(title, chosen) { value -> onLook { it.with(value) } }

    @Composable
    fun Switch(title: Int, isOn: Boolean, isEnabled: Boolean = true, with: SessionLook.(Boolean) -> SessionLook) =
        SwitchRow(stringResource(title), isOn, isEnabled = isEnabled) { value -> onLook { it.with(value) } }

    if (layout.isBuiltIn) Explanation(stringResource(R.string.layout_built_in_text))
    else Column(
        Modifier
            .fillMaxWidth()
            .clickable(onClickLabel = stringResource(R.string.layout_rename_action), role = Role.Button, onClick = onRename)
            .heightIn(min = 56.dp)
            .padding(vertical = 8.dp),
        Arrangement.Center,
    ) {
        Text(stringResource(R.string.view_name), style = MaterialTheme.typography.bodyLarge)
        Text(layout.name, color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.bodyMedium)
    }
    Section(R.string.layout_first_line) {
        Choice(R.string.field_status, MARKS, look.status) { copy(status = it) }
        val canBeBeside = look.status == SessionLook.Mark.Symbol
        // What shows, and not what comes back with the circle.
        val place = if (canBeBeside) look.title else SessionLook.Title.Below
        Choice(R.string.layout_title_place, TITLES, place, canBeBeside) { copy(title = it) }
        if (!canBeBeside) SmallText(stringResource(R.string.layout_title_hint), maxLines = Int.MAX_VALUE)
    }
    Section(R.string.layout_pills) {
        Pill(R.string.field_project, look.project) { copy(project = it) }
        Pill(R.string.field_account, look.account) { copy(account = it) }
        Pill(R.string.field_agent, look.agent) { copy(agent = it) }
        Pill(R.string.field_machine, look.machine) { copy(machine = it) }
        Choice(R.string.layout_project_place, PLACES, look.projectPlace) { copy(projectPlace = it) }
        if (look.projectPlace == SessionLook.ProjectPlace.Picture) SmallText(stringResource(R.string.layout_place_picture_hint), maxLines = Int.MAX_VALUE)
        SmallText(stringResource(R.string.layout_pills_hint), maxLines = Int.MAX_VALUE)
    }
    Section(R.string.layout_work) {
        Choice(R.string.layout_progress, PROGRESSES, look.progress) { copy(progress = it) }
        Switch(R.string.layout_wide_bars, look.wideBars, look.hasProgressLine) { copy(wideBars = it) }
        BranchChoice(look.branches) { value -> onLook { it.copy(branches = value) } }
        Choice(R.string.layout_pulls, PULLS, look.pulls) { copy(pulls = it) }
        if (look.pulls == SessionLook.Pulls.Problems) SmallText(stringResource(R.string.layout_problem_hint), maxLines = Int.MAX_VALUE)
        Choice(R.string.layout_context, CONTEXTS, look.context) { copy(context = it) }
        Switch(R.string.layout_summary, look.summary) { copy(summary = it) }
        Switch(R.string.layout_last_activity, look.lastActivity) { copy(lastActivity = it) }
    }
    Explanation(stringResource(R.string.layout_always))
}

private val MARKS = listOf(
    SessionLook.Mark.Label to R.string.layout_label,
    SessionLook.Mark.Symbol to R.string.layout_circle,
)

private val TITLES = listOf(
    SessionLook.Title.Below to R.string.layout_title_below,
    SessionLook.Title.Beside to R.string.layout_title_beside,
)

private val PLACES = listOf(
    SessionLook.ProjectPlace.Pills to R.string.layout_place_pills,
    SessionLook.ProjectPlace.Picture to R.string.layout_place_picture,
    SessionLook.ProjectPlace.AfterTitle to R.string.layout_place_after_title,
)

private val FIELDS = listOf(
    SessionLook.Field.Name to R.string.layout_name,
    SessionLook.Field.Icon to R.string.layout_icon,
    SessionLook.Field.Hidden to R.string.layout_hidden,
)

private val PROGRESSES = listOf(
    SessionLook.Progress.Line to R.string.layout_line,
    SessionLook.Progress.Numbers to R.string.layout_numbers,
    SessionLook.Progress.Count to R.string.layout_count,
    SessionLook.Progress.Hidden to R.string.layout_hidden,
)

private val PULLS = listOf(
    SessionLook.Pulls.All to R.string.layout_with_checks,
    SessionLook.Pulls.ChecksUnlessPassed to R.string.layout_checks_unless_passed,
    SessionLook.Pulls.Problems to R.string.layout_problems,
    SessionLook.Pulls.Summary to R.string.layout_pulls_summary,
    SessionLook.Pulls.Hidden to R.string.layout_hidden,
)

private val CONTEXTS = listOf(
    SessionLook.Context.Pie to R.string.layout_always_shown,
    SessionLook.Context.From80 to R.string.layout_from_80,
    SessionLook.Context.Hidden to R.string.layout_hidden,
)

/** One of a few values, each with its text, in a menu. */
@Composable
internal fun <Value> ChoiceOf(
    title: Int,
    values: List<Pair<Value, Int>>,
    chosen: Value,
    isEnabled: Boolean = true,
    onChoose: (Value) -> Unit,
) = ChoiceRow(
    stringResource(title),
    values.map { it.first },
    chosen,
    { value -> stringResource(values.first { it.first == value }.second) },
    isEnabled = isEnabled,
    onChoose = onChoose,
)

/**
 * The three choices of a pill beside its name, so that all four pills are seen at once. The choices are
 * below the name where they do not fit beside it, and with large text they are in a menu.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun PillChoice(title: Int, chosen: SessionLook.Field, onChoose: (SessionLook.Field) -> Unit) {
    if (LocalDensity.current.fontScale > LARGEST_USUAL) return ChoiceOf(title, FIELDS, chosen, onChoose = onChoose)
    val name = stringResource(title)
    FlowRow(
        Modifier.fillMaxWidth().padding(vertical = 4.dp),
        Arrangement.SpaceBetween,
        itemVerticalAlignment = Alignment.CenterVertically,
    ) {
        // Each segment says it to TalkBack.
        Text(name, Modifier.padding(end = 8.dp).clearAndSetSemantics {}, style = MaterialTheme.typography.bodyLarge)
        SingleChoiceSegmentedButtonRow {
            FIELDS.forEachIndexed { at, (field, label) ->
                val text = stringResource(label)
                val spoken = stringResource(R.string.layout_pill_spoken, name, text)
                SegmentedButton(
                    field == chosen,
                    { onChoose(field) },
                    SegmentedButtonDefaults.itemShape(at, FIELDS.size),
                    icon = {}, // three of them have no room for a mark
                ) { Text(text, Modifier.clearAndSetSemantics { contentDescription = spoken }, style = MaterialTheme.typography.labelMedium, maxLines = 1) }
            }
        }
    }
}

@Composable
private fun BranchChoice(chosen: SessionLook.Branches, onChoose: (SessionLook.Branches) -> Unit) {
    ChoiceRow(
        stringResource(R.string.layout_branches),
        SessionLook.Branches.entries,
        chosen,
        { value ->
            when {
                value.most != null -> stringResource(R.string.layout_up_to, value.most)
                value == SessionLook.Branches.OneLine -> stringResource(R.string.layout_one_line)
                else -> stringResource(R.string.layout_hidden)
            }
        },
        onChoose = onChoose,
    )
    if (chosen.most != null) SmallText(stringResource(R.string.layout_up_to_hint), maxLines = Int.MAX_VALUE)
}
