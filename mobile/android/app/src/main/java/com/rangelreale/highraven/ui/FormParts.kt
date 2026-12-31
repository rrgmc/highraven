package com.rangelreale.highraven.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.indication
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.PrimaryScrollableTabRow
import androidx.compose.material3.Switch
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.minimumInteractiveComponentSize
import androidx.compose.material3.ripple
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.Choice
import com.rangelreale.highraven.meaning.FilterField
import com.rangelreale.highraven.meaning.FilterValue
import com.rangelreale.highraven.meaning.FilterValues
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.choiceOf
import com.rangelreale.highraven.meaning.filterAges
import com.rangelreale.highraven.meaning.named
import com.rangelreale.highraven.meaning.oldProjects
import com.rangelreale.highraven.meaning.with
import com.rangelreale.highraven.store.BoardData
import java.time.Instant

// The parts of the forms of every type of view.

/** A tab of a form. One that has a filter is marked while something is chosen in it. */
internal class FormTab(@param:StringRes val title: Int, val isMarked: Boolean = false, val content: @Composable ColumnScope.() -> Unit)

/** One of them at a time, each with a scroll of its own. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun FormTabs(tabs: List<FormTab>, modifier: Modifier = Modifier) = Column(modifier.fillMaxSize()) {
    var chosen by rememberSaveable { mutableIntStateOf(0) }
    val current = chosen.coerceIn(tabs.indices)
    PrimaryScrollableTabRow(current, edgePadding = 4.dp, minTabWidth = 48.dp) {
        tabs.forEachIndexed { at, tab ->
            Tab(
                selected = at == current,
                onClick = { chosen = at },
                text = {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                        if (tab.isMarked) {
                            Icon(painterResource(R.drawable.ic_filter), stringResource(R.string.form_filtered), Modifier.size(16.dp))
                        }
                        Text(stringResource(tab.title), maxLines = 1)
                    }
                },
                unselectedContentColor = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
    key(current) { Reading(Modifier.weight(1f), tabs[current].content) }
}

private val HOW = listOf(FilterField.Status, FilterField.Active, FilterField.Attention, FilterField.Switches)

/** The fields of the filter in two tabs: how things go, and where. */
private enum class FilterPart(@param:StringRes val title: Int, val fields: List<FilterField>) {
    Status(R.string.form_status, HOW),
    Place(R.string.form_place, FilterField.entries - HOW),
    ;

    fun isSetIn(filter: SessionFilter): Boolean =
        fields.any { it.of(filter) != SessionFilter.Field() } || (this == Status && filter.maxAge != SessionFilter().maxAge)
}

/**
 * The filter that every type has: for each field the values that there are, each of which can be
 * asked for or left out. A value that nothing has any more stays, and is marked. [archived] is for
 * the sessions alone, and stands among the statuses, as "Hidden".
 */
@Composable
internal fun filterTabs(
    state: BoardState,
    filter: SessionFilter,
    onChange: ((SessionFilter) -> SessionFilter) -> Unit,
    archived: Choice? = null,
    onArchived: () -> Unit = {},
    onClear: () -> Unit = { onChange { SessionFilter() } },
): List<FormTab> {
    val choices = rememberFilterChoices(state, filter)
    return FilterPart.entries.map { part ->
        val isOnlyArchived = archived == Choice.Only
        FormTab(part.title, part.isSetIn(filter) || (part == FilterPart.Status && isOnlyArchived)) {
            Column {
                SmallText(stringResource(R.string.form_filter_hint), maxLines = Int.MAX_VALUE)
                FilterFields(part.fields, choices, state, filter, onChange) { field ->
                    if (field == FilterField.Status && archived != null) {
                        ValueChip(stringResource(R.string.form_archived), toneOf(StatusKind.Ended).shades.mark, DotShape.Round, archived, isGone = false, onTap = onArchived)
                    }
                }
                if (part == FilterPart.Status) AgeRow(filter, onChange)
                // Of both tabs.
                TextButton(onClear, enabled = filter != SessionFilter() || isOnlyArchived) { Text(stringResource(R.string.form_clear)) }
            }
        }
    }
}

/** What the fields of a form offer, for as long as it is open. */
internal class FilterChoices(val values: FilterValues, val seen: Map<FilterField, Set<String>>)

@Composable
internal fun rememberFilterChoices(state: BoardState, filter: SessionFilter): FilterChoices {
    // As they were when it opened, or when they were loaded: no button moves under the finger.
    val values = remember(state.isLive, state.data.archived != null) {
        val sessions = state.data.sessions + state.data.archived.orEmpty()
        FilterValues.from(
            sessions, state.data.categories, state.data.attention, oldProjects(sessions, state.data.looks, Instant.now()),
        )
    }
    // One that only the filter had does not go with the tap that lets go of it.
    val seen = remember { FilterField.entries.associateWith { mutableSetOf<String>() } }
    for (field in FilterField.entries) field.of(filter).let { seen.getValue(field) += it.include + it.exclude }
    return FilterChoices(values, seen)
}

/** The [fields] that have something to choose, one below the other. */
@Composable
internal fun FilterFields(
    fields: List<FilterField>,
    choices: FilterChoices,
    state: BoardState,
    filter: SessionFilter,
    onChange: ((SessionFilter) -> SessionFilter) -> Unit,
    /** What comes after the values of a field. */
    more: @Composable (FilterField) -> Unit = {},
) {
    for (field in fields) {
        if (!choices.values.offers(field, filter)) continue
        Values(field, choices.values.of(field, filter, choices.seen.getValue(field)), filter, state.data, { value ->
            onChange { it.with(field, value, it.choiceOf(field, value).next) }
        }) { more(field) }
    }
}

@Composable
private fun AgeRow(filter: SessionFilter, onChange: ((SessionFilter) -> SessionFilter) -> Unit) = ChoiceRow(
    stringResource(R.string.form_age),
    filterAges(filter.maxAge),
    filter.maxAge,
    { age -> Texts.maxAge(age).replaceFirstChar(Char::uppercaseChar) },
    Modifier.padding(top = 8.dp),
) { age -> onChange { it.copy(maxAge = age) } }

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Values(
    field: FilterField,
    values: List<FilterValue>,
    filter: SessionFilter,
    data: BoardData,
    onTap: (String) -> Unit,
    more: @Composable () -> Unit,
) {
    Text(
        stringResource(nameOf(field)),
        Modifier.padding(top = 12.dp).semantics { heading() },
        style = MaterialTheme.typography.titleSmall,
    )
    if (values.isEmpty()) SmallText(stringResource(R.string.form_none_yet))
    // With large text a chip is higher than what a finger needs, and leaves no room by itself.
    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        values.forEach {
            ValueChip(
                textOf(field, it.value, data.attention),
                dotOf(field, it.value, data.categories),
                // As in the rows.
                if (field == FilterField.Status) shapeOfStatus(it.value) else DotShape.Round,
                filter.choiceOf(field, it.value),
                it.isGone,
                // Who owns it tells two of the same name apart.
                fullName = it.value.takeIf { name -> field == FilterField.Project && name.isNotEmpty() },
            ) { onTap(it.value) }
        }
        more()
    }
    if (values.any { it.isGone }) SmallText(stringResource(R.string.form_gone), maxLines = Int.MAX_VALUE)
}

/** From "any" to "only this" to "not this". No button of the system has three such states. */
@Composable
private fun ValueChip(text: String, dot: Color?, shape: DotShape, choice: Choice, isGone: Boolean, fullName: String? = null, onTap: () -> Unit) {
    val shades = when (choice) {
        Choice.Any -> null
        Choice.Only -> Tone.Busy.shades
        Choice.Not -> Tone.Bad.shades
    }
    val line = shades?.mark ?: MaterialTheme.colorScheme.outline
    val ink = shades?.ink ?: if (isGone) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface
    val said = stringResource(
        when (choice) {
            Choice.Any -> R.string.choice_any
            Choice.Only -> R.string.choice_only
            Choice.Not -> R.string.choice_not
        },
    )
    val next = stringResource(
        when (choice) {
            Choice.Any -> R.string.choice_any_next
            Choice.Only -> R.string.choice_only_next
            Choice.Not -> R.string.choice_not_next
        },
    )
    val spoken = if (isGone) stringResource(R.string.form_gone_spoken, fullName ?: text) else fullName
    val touches = remember { MutableInteractionSource() }
    Row(
        Modifier
            .clickable(touches, indication = null, onClickLabel = next, role = Role.Button, onClick = onTap)
            .minimumInteractiveComponentSize()
            .semantics {
                if (spoken != null) contentDescription = spoken
                stateDescription = said
            }
            .clip(CircleShape)
            .indication(touches, ripple())
            .background(shades?.fill ?: Color.Transparent)
            .drawBehind {
                val width = 1.dp.toPx()
                drawRoundRect(
                    line,
                    Offset(width / 2, width / 2),
                    Size(size.width - width, size.height - width),
                    CornerRadius(size.height / 2),
                    Stroke(width, pathEffect = if (isGone) PathEffect.dashPathEffect(floatArrayOf(4.dp.toPx(), 3.dp.toPx())) else null),
                )
            }
            .heightIn(min = 36.dp)
            .padding(start = 10.dp, end = 14.dp, top = 6.dp, bottom = 6.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        // With room for the mark in every state, so that a tap moves nothing.
        Box(Modifier.size(16.dp), contentAlignment = Alignment.Center) {
            when (choice) {
                Choice.Any -> if (dot != null) Dot(dot, shape = shape)
                Choice.Only -> Icon(painterResource(R.drawable.ic_done), contentDescription = null, tint = ink)
                Choice.Not -> Icon(painterResource(R.drawable.ic_clear), contentDescription = null, tint = ink)
            }
        }
        Text(
            text,
            color = ink,
            style = MaterialTheme.typography.labelLarge,
            textDecoration = if (choice == Choice.Not) TextDecoration.LineThrough else null,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@StringRes
private fun nameOf(field: FilterField): Int = when (field) {
    FilterField.Active -> R.string.field_active
    FilterField.Status -> R.string.field_status
    FilterField.Attention -> R.string.field_attention
    FilterField.Switches -> R.string.field_switches
    FilterField.Category -> R.string.field_category
    FilterField.Project -> R.string.field_project
    FilterField.Machine -> R.string.field_machine
    FilterField.Account -> R.string.field_account
    FilterField.Agent -> R.string.field_agent
}

/** One that only a newer version knows, or that nothing has any more, is written as it is. */
@Composable
private fun textOf(field: FilterField, value: String, attention: AttentionChoices): String = when (field) {
    FilterField.Active -> if (value == SessionFilter.ACTIVE_NOW) stringResource(R.string.form_active_now) else value
    FilterField.Status -> Texts.statusValue(value)
    FilterField.Attention -> Texts.level(attention, value)
    FilterField.Switches -> Texts.switchName(attention, value)
    FilterField.Agent -> Texts.agent(value)
    FilterField.Project -> Texts.project(value)
    else -> value
}.ifEmpty {
    when (field) {
        FilterField.Category -> Texts.UNCATEGORIZED
        FilterField.Project -> stringResource(R.string.no_project)
        FilterField.Machine -> stringResource(R.string.no_machine)
        FilterField.Account -> stringResource(R.string.no_account)
        else -> stringResource(R.string.no_agent)
    }
}

private fun shapeOfStatus(value: String): DotShape = when (value) {
    StatusKind.SetAside.wire -> DotShape.Square
    SessionFilter.NEEDS_APPROVAL -> DotShape.Lock
    else -> DotShape.Round
}

@Composable
private fun dotOf(field: FilterField, value: String, categories: Categories): Color? = when (field) {
    // An approval is a part of what needs me.
    FilterField.Status -> (if (value == SessionFilter.NEEDS_APPROVAL) StatusKind.NeedsYou else named<StatusKind>(value))?.let { toneOf(it).shades.mark }
    FilterField.Category -> categories.categories.find { it.name.equals(value, ignoreCase = true) }?.let { colorFrom(it.color) }
    else -> null
}

/** One of a few, in a menu. */
@Composable
internal fun <Value> ChoiceRow(
    title: String,
    choices: List<Value>,
    chosen: Value,
    textOf: @Composable (Value) -> String,
    modifier: Modifier = Modifier,
    /** Off where the choice would change nothing. */
    isEnabled: Boolean = true,
    titleStyle: TextStyle = MaterialTheme.typography.bodyLarge,
    onChoose: (Value) -> Unit,
) {
    var isOpen by remember { mutableStateOf(false) }
    Box(modifier) {
        Row(
            Modifier
                .fillMaxWidth()
                .clickable(isEnabled, onClickLabel = stringResource(R.string.form_choose), role = Role.DropdownList) { isOpen = true }
                .alpha(if (isEnabled) 1f else DISABLED)
                .heightIn(min = 56.dp)
                .padding(vertical = 8.dp),
            horizontalArrangement = Arrangement.spacedBy(12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column(Modifier.weight(1f)) {
                Text(title, style = titleStyle)
                Text(textOf(chosen), color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.bodyMedium)
            }
            Icon(painterResource(R.drawable.ic_unfolded), contentDescription = null, tint = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        DropdownMenu(isOpen, { isOpen = false }) {
            for (choice in choices) {
                val isChosen = choice == chosen
                val said = stringResource(if (isChosen) R.string.chosen else R.string.not_chosen)
                DropdownMenuItem(
                    text = { Text(textOf(choice)) },
                    onClick = {
                        isOpen = false
                        onChoose(choice)
                    },
                    modifier = Modifier.widthIn(min = 200.dp).semantics { stateDescription = said },
                    trailingIcon = { if (isChosen) Icon(painterResource(R.drawable.ic_done), contentDescription = null) },
                )
            }
        }
    }
}

@Composable
internal fun SwitchRow(
    title: String,
    isOn: Boolean,
    hint: String? = null,
    /** Off where it would change nothing. */
    isEnabled: Boolean = true,
    onChange: (Boolean) -> Unit,
) = Row(
    Modifier
        .fillMaxWidth()
        .toggleable(isOn, isEnabled, Role.Switch, onValueChange = onChange)
        .alpha(if (isEnabled) 1f else DISABLED)
        .heightIn(min = 56.dp)
        .padding(vertical = 8.dp),
    horizontalArrangement = Arrangement.spacedBy(16.dp),
    verticalAlignment = Alignment.CenterVertically,
) {
    Column(Modifier.weight(1f)) {
        Text(title, style = MaterialTheme.typography.bodyLarge)
        if (hint != null) SmallText(hint, maxLines = Int.MAX_VALUE)
    }
    Switch(isOn, onCheckedChange = null)
}
