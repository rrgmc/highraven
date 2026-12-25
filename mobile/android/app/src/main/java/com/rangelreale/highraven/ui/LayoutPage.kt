package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.SessionLayout
import com.rangelreale.highraven.meaning.SessionLook

/**
 * What a layout chooses, with the preview at the top while the choices scroll below it. With large text
 * or in a low window it scrolls with them. A built-in one has only its preview, and offers a copy.
 */
@Composable
internal fun LayoutChoices(
    layout: SessionLayout,
    modifier: Modifier,
    onLook: ((SessionLook) -> SessionLook) -> Unit,
    onRename: () -> Unit,
    onDuplicate: () -> Unit,
) = BoxWithConstraints(modifier.fillMaxSize()) {
    val height = maxHeight
    val hasRoom = height >= ROOM_FOR_BOTH && LocalDensity.current.fontScale <= LARGEST_FOR_BOTH
    when {
        layout.isBuiltIn -> Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
            ReadingColumn(Modifier.align(Alignment.CenterHorizontally)) {
                Explanation(stringResource(R.string.layout_built_in_text))
                OutlinedButton(onDuplicate) { Text(stringResource(R.string.view_duplicate)) }
            }
            Preview(layout.look)
        }
        hasRoom -> Column(Modifier.fillMaxSize()) {
            Preview(layout.look, height * PART_OF_PREVIEW)
            Reading(Modifier.weight(1f)) { Choices(layout, onLook, onRename) }
        }
        else -> Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
            Preview(layout.look)
            ReadingColumn(Modifier.align(Alignment.CenterHorizontally)) { Choices(layout, onLook, onRename) }
        }
    }
}

/** Below this the choices would have too little room beside the preview: a phone held sideways. */
private val ROOM_FOR_BOTH = 480.dp

/** With larger text, a third of the height holds about one session. */
private const val LARGEST_FOR_BOTH = 1.3f

/** About a third of the whole window. */
private const val PART_OF_PREVIEW = 0.38f

@Composable
private fun Preview(
    look: SessionLook,
    /** With a scroll of its own within it. */
    height: Dp? = null,
) = Column(if (height == null) Modifier else Modifier.height(height)) {
    Surface(Modifier.fillMaxWidth(), color = MaterialTheme.colorScheme.surfaceContainer) {
        PreviewTitle(Modifier.padding(horizontal = 16.dp, vertical = 4.dp))
    }
    LayoutRows(look, if (height == null) Modifier else Modifier.weight(1f).verticalScroll(rememberScrollState()))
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
        ChoiceRow(
            stringResource(title),
            values.map { it.first },
            chosen,
            { value -> stringResource(values.first { it.first == value }.second) },
            isEnabled = isEnabled,
        ) { value -> onLook { it.with(value) } }

    @Composable
    fun Switch(title: Int, isOn: Boolean, hint: Int? = null, isEnabled: Boolean = true, with: SessionLook.(Boolean) -> SessionLook) =
        SwitchRow(stringResource(title), isOn, hint?.let { stringResource(it) }, isEnabled) { value -> onLook { it.with(value) } }

    Column(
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
    Section(R.string.layout_rows) {
        Choice(R.string.field_state, marksWith(R.string.layout_circle), look.state) { copy(state = it) }
        Choice(R.string.field_status, marksWith(R.string.layout_square), look.status) { copy(status = it) }
        Choice(R.string.layout_space, SPACINGS, look.spacing) { copy(spacing = it) }
        Switch(R.string.layout_highlight, look.highlightsLatest, R.string.layout_highlight_hint) { copy(highlightsLatest = it) }
        Switch(R.string.layout_highlight_fades, look.highlightFades, R.string.layout_highlight_fades_hint, look.highlightsLatest) { copy(highlightFades = it) }
        Switch(R.string.layout_stripes, look.stripes) { copy(stripes = it) }
    }
    Section(R.string.layout_pills) {
        Choice(R.string.field_project, FIELDS, look.project) { copy(project = it) }
        Choice(R.string.field_account, ACCOUNT_FIELDS, look.account) { copy(account = it) }
        Choice(R.string.field_agent, FIELDS, look.agent) { copy(agent = it) }
        Choice(R.string.field_machine, FIELDS, look.machine) { copy(machine = it) }
        Choice(R.string.layout_context, CONTEXTS, look.context) { copy(context = it) }
        Switch(R.string.layout_last_activity, look.lastActivity) { copy(lastActivity = it) }
    }
    Section(R.string.layout_work) {
        Choice(R.string.layout_progress, PROGRESSES, look.progress) { copy(progress = it) }
        Switch(R.string.layout_summary, look.summary) { copy(summary = it) }
        BranchChoice(look, onLook)
        Choice(R.string.layout_pulls, PULLS, look.pulls) { copy(pulls = it) }
        SmallText(stringResource(R.string.layout_problem_hint), maxLines = Int.MAX_VALUE)
        // Without the pull requests nothing has checks.
        Choice(R.string.layout_checks, CHECKS, look.checks, isEnabled = look.pulls != SessionLook.Pulls.Hidden) { copy(checks = it) }
    }
    Explanation(stringResource(R.string.layout_always))
}

private fun marksWith(symbol: Int) = listOf(
    SessionLook.Mark.Label to R.string.layout_label,
    SessionLook.Mark.Symbol to symbol,
    SessionLook.Mark.Hidden to R.string.layout_hidden,
)

private val SPACINGS = listOf(
    SessionLook.Spacing.Tight to R.string.layout_small,
    SessionLook.Spacing.Medium to R.string.layout_medium,
    SessionLook.Spacing.Wide to R.string.layout_large,
)

private val FIELDS = fieldsWith(R.string.layout_when_different)
private val ACCOUNT_FIELDS = fieldsWith(R.string.layout_with_several_accounts)

private fun fieldsWith(whenDifferent: Int) = listOf(
    SessionLook.Field.Always to R.string.layout_always_shown,
    SessionLook.Field.WhenDifferent to whenDifferent,
    SessionLook.Field.Icon to R.string.layout_as_icon,
    SessionLook.Field.Hidden to R.string.layout_hidden,
)

private val CONTEXTS = listOf(
    SessionLook.Context.Number to R.string.layout_number,
    SessionLook.Context.From80 to R.string.layout_from_80,
    SessionLook.Context.Hidden to R.string.layout_hidden,
)

private val PROGRESSES = listOf(
    SessionLook.Progress.Bar to R.string.layout_bar,
    SessionLook.Progress.Count to R.string.layout_count,
    SessionLook.Progress.Hidden to R.string.layout_hidden,
)

private val PULLS = listOf(
    SessionLook.Pulls.All to R.string.layout_all,
    SessionLook.Pulls.Problems to R.string.layout_problems,
    SessionLook.Pulls.Hidden to R.string.layout_hidden,
)

private val CHECKS = listOf(
    SessionLook.ChecksShown.Always to R.string.layout_always_shown,
    SessionLook.ChecksShown.UnlessPassed to R.string.layout_unless_passed,
    SessionLook.ChecksShown.Hidden to R.string.layout_hidden,
)

/** In one menu with its number. What only the desktop offers shows as what comes nearest, and stays until another is chosen. */
@Composable
private fun BranchChoice(look: SessionLook, onLook: ((SessionLook) -> SessionLook) -> Unit) {
    val most = look.mostBranches
    // The number of branches, or one of the two that have none.
    val chosen: Any = most ?: look.repositories
    val values = listOf<Any>(SessionLook.Repositories.OneLine) + (1..SessionLook.MOST_BRANCHES) + SessionLook.Repositories.Hidden
    ChoiceRow(
        stringResource(R.string.layout_branches),
        values,
        chosen,
        { value ->
            when (value) {
                is Int -> stringResource(R.string.layout_at_most, value)
                SessionLook.Repositories.OneLine -> stringResource(R.string.layout_one_line)
                else -> stringResource(R.string.layout_hidden)
            }
        },
    ) { value ->
        if (value == chosen) return@ChoiceRow
        onLook {
            when (value) {
                is Int -> it.copy(repositories = SessionLook.Repositories.AtMost, mostRepositories = value)
                is SessionLook.Repositories -> it.copy(repositories = value)
                else -> it
            }
        }
    }
    if (most != null) SmallText(stringResource(R.string.layout_at_most_hint), maxLines = Int.MAX_VALUE)
}
