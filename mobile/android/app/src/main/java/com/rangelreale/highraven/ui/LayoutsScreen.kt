package com.rangelreale.highraven.ui

import androidx.activity.compose.BackHandler
import androidx.annotation.StringRes
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.SessionLayout
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.countUsing
import com.rangelreale.highraven.store.ViewList

private enum class LayoutAction(@param:StringRes val label: Int) {
    Duplicate(R.string.view_duplicate),
    Rename(R.string.view_rename),
    Reset(R.string.layout_reset),
    Delete(R.string.view_delete),
}

/** A built-in one keeps its name and stays. Once it was changed, it can look again as it came. */
private fun SessionLayouts.actionsFor(layout: SessionLayout): List<LayoutAction> = when {
    !layout.isBuiltIn -> listOf(LayoutAction.Duplicate, LayoutAction.Rename, LayoutAction.Delete)
    isChanged(layout.id) -> listOf(LayoutAction.Duplicate, LayoutAction.Reset)
    else -> listOf(LayoutAction.Duplicate)
}

/** The session layouts of this device, and over them the page of one. Each change counts at once. */
@Composable
internal fun LayoutsScreen(
    layouts: SessionLayouts,
    views: Views,
    onChange: ((SessionLayouts) -> SessionLayouts) -> Unit,
    onBack: () -> Unit,
    messages: SnackbarHostState = remember { SnackbarHostState() },
) {
    var opened by rememberSaveable { mutableStateOf<String?>(null) }
    var renaming by rememberSaveable { mutableStateOf<String?>(null) }
    var deleting by rememberSaveable { mutableStateOf<String?>(null) }
    var resetting by rememberSaveable { mutableStateOf<String?>(null) }
    var isAdding by rememberSaveable { mutableStateOf(false) }
    val behind = rememberSaveableStateHolder()

    fun act(layout: SessionLayout, action: LayoutAction) = when (action) {
        LayoutAction.Duplicate -> {
            val id = ViewList.newId()
            onChange { it.duplicated(layout.id, id) }
            opened = id
        }
        LayoutAction.Rename -> renaming = layout.id
        LayoutAction.Reset -> resetting = layout.id
        LayoutAction.Delete -> deleting = layout.id
    }

    val shown = opened?.let { layouts[it] }
    if (shown != null) {
        BackHandler { opened = null }
        Page(
            shown.name,
            onBack = { opened = null },
            messages,
            actions = { LayoutMenu(shown, layouts.actionsFor(shown)) { act(shown, it) } },
            subject = useOf(shown, layouts, views),
        ) { modifier ->
            LayoutChoices(
                shown,
                layouts.rows,
                modifier,
                onLook = { how -> onChange { all -> all[shown.id]?.let { all.withLook(it.id, how(it.look)) } ?: all } },
                onRename = { renaming = shown.id },
            )
        }
    } else {
        behind.SaveableStateProvider("layouts") {
            LayoutList(layouts, views, onChange, onBack, messages, onAdd = { isAdding = true }, onOpen = { opened = it.id }, ::act)
        }
    }

    if (isAdding) {
        NameDialog(R.string.layout_add_title, R.string.view_add_yes, stringResource(R.string.layout_new), onDismiss = { isAdding = false }) { name ->
            isAdding = false
            val id = ViewList.newId()
            onChange { it.added(id, name, SessionLook()) }
            opened = id
        }
    }
    renaming?.let { layouts[it] }?.let { layout ->
        NameDialog(R.string.layout_rename_title, R.string.view_rename_yes, layout.name, onDismiss = { renaming = null }) { name ->
            renaming = null
            onChange { it.renamed(layout.id, name) }
        }
    }
    resetting?.let { layouts[it] }?.let { layout ->
        ResetDialog(layout, useOf(layout, layouts, views), onDismiss = { resetting = null }) {
            resetting = null
            onChange { it.reset(layout.id) }
        }
    }
    deleting?.let { layouts[it] }?.let { layout ->
        DeleteDialog(layout, layouts, views, onDismiss = { deleting = null }) {
            deleting = null
            opened = null
            onChange { it.without(layout.id) }
        }
    }
}

@Composable
private fun ResetDialog(layout: SessionLayout, use: String, onDismiss: () -> Unit, onReset: () -> Unit) = AlertDialog(
    onDismissRequest = onDismiss,
    confirmButton = { TextButton(onReset) { Text(stringResource(R.string.layout_reset_yes)) } },
    dismissButton = { TextButton(onDismiss) { Text(stringResource(R.string.cancel)) } },
    title = { Text(stringResource(R.string.layout_reset_title, layout.name)) },
    text = { Text(stringResource(R.string.layout_reset_text) + " " + use) },
)

@Composable
private fun DeleteDialog(layout: SessionLayout, layouts: SessionLayouts, views: Views, onDismiss: () -> Unit, onDelete: () -> Unit) {
    val count = views.countUsing(layout.id, layouts)
    val isDefault = layout.id == layouts.standard.id
    val next = (if (isDefault) layouts.without(layout.id) else layouts).standard.name
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = { TextButton(onDelete) { Text(stringResource(R.string.view_delete_yes)) } },
        dismissButton = { TextButton(onDismiss) { Text(stringResource(R.string.cancel)) } },
        title = { Text(stringResource(R.string.view_delete_title, layout.name)) },
        text = {
            val parts = listOfNotNull(
                if (count == 0) stringResource(R.string.layout_unused) else pluralStringResource(R.plurals.layout_delete_text, count, count, next),
                if (isDefault) stringResource(R.string.layout_delete_default, next) else null,
            )
            Text(parts.joinToString(" "))
        },
    )
}

/** "2 views use this layout" */
@Composable
private fun useOf(layout: SessionLayout, layouts: SessionLayouts, views: Views): String {
    val count = views.countUsing(layout.id, layouts)
    return if (count == 0) stringResource(R.string.layout_unused) else pluralStringResource(R.plurals.layout_used, count, count)
}

@Composable
private fun LayoutList(
    layouts: SessionLayouts,
    views: Views,
    onChange: ((SessionLayouts) -> SessionLayouts) -> Unit,
    onBack: () -> Unit,
    messages: SnackbarHostState,
    onAdd: () -> Unit,
    onOpen: (SessionLayout) -> Unit,
    onAct: (SessionLayout, LayoutAction) -> Unit,
) = Page(stringResource(R.string.layouts), onBack, messages) { modifier ->
    Reading(modifier) {
        AllLists(layouts.rows) { how -> onChange { it.copy(rows = how(it.rows)) } }
        Explanation(stringResource(R.string.layouts_text))
        Column {
            ChoiceRow(stringResource(R.string.layout_default), layouts.all, layouts.standard, { it.name }) { chosen ->
                onChange { it.withDefault(chosen.id) }
            }
            SmallText(stringResource(R.string.layout_default_hint), maxLines = Int.MAX_VALUE)
        }
        for ((title, group) in listOf(R.string.layouts_own to layouts.own, R.string.layouts_built_in to layouts.all.filter { it.isBuiltIn })) {
            Column {
                Text(stringResource(title), Modifier.semantics { heading() }, style = MaterialTheme.typography.titleSmall)
                if (group.isEmpty()) SmallText(stringResource(R.string.layouts_none), Modifier.padding(vertical = 8.dp), maxLines = Int.MAX_VALUE)
                for (layout in group) {
                    LayoutRow(layout, layouts, useOf(layout, layouts, views), { onOpen(layout) }) { onAct(layout, it) }
                }
                if (title == R.string.layouts_own) Button(onAdd, Modifier.padding(top = 8.dp)) { Text(stringResource(R.string.layout_add)) }
            }
        }
    }
}

/** How the rows of every view look, whatever its layout is. */
@Composable
private fun AllLists(rows: RowsLook, onChange: ((RowsLook) -> RowsLook) -> Unit) = Column {
    Text(stringResource(R.string.layouts_all), Modifier.semantics { heading() }, style = MaterialTheme.typography.titleSmall)
    ChoiceOf(R.string.layouts_highlight, HIGHLIGHTS, rows.highlight) { value -> onChange { it.copy(highlight = value) } }
    SmallText(stringResource(R.string.layouts_highlight_hint), maxLines = Int.MAX_VALUE)
    ChoiceOf(R.string.layouts_space, SPACINGS, rows.spacing) { value -> onChange { it.copy(spacing = value) } }
    SwitchRow(stringResource(R.string.layouts_stripes), rows.stripes) { value -> onChange { it.copy(stripes = value) } }
    SwitchRow(stringResource(R.string.layouts_edges), rows.edges) { value -> onChange { it.copy(edges = value) } }
}

private val HIGHLIGHTS = listOf(
    RowsLook.Highlighted.Off to R.string.layouts_highlight_off,
    RowsLook.Highlighted.Fades to R.string.layouts_highlight_fades,
    RowsLook.Highlighted.Stays to R.string.layouts_highlight_stays,
)

private val SPACINGS = listOf(
    RowsLook.Spacing.Tight to R.string.layouts_small,
    RowsLook.Spacing.Medium to R.string.layouts_medium,
    RowsLook.Spacing.Wide to R.string.layouts_large,
)

@Composable
private fun LayoutRow(layout: SessionLayout, layouts: SessionLayouts, use: String, onOpen: () -> Unit, onAct: (LayoutAction) -> Unit) =
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(
            Modifier
                .weight(1f)
                .clickable(role = Role.Button, onClick = onOpen)
                .heightIn(min = 56.dp)
                .padding(vertical = 8.dp),
            Arrangement.spacedBy(2.dp, Alignment.CenterVertically),
        ) {
            BadgeLine {
                Text(layout.name, style = MaterialTheme.typography.bodyLarge, maxLines = 2, overflow = TextOverflow.Ellipsis)
                if (layout.id == layouts.standard.id) Badge(stringResource(R.string.layout_is_default), Tone.Neutral)
                if (layouts.isChanged(layout.id)) Badge(stringResource(R.string.layout_is_changed), Tone.Neutral)
            }
            PURPOSES[layout.id]?.let { SmallText(stringResource(it), maxLines = 3) }
            SmallText(use, maxLines = 2)
        }
        LayoutMenu(layout, layouts.actionsFor(layout), onAct)
    }

/** Of the built-in ones, as docs/mobile.md has them. */
private val PURPOSES = mapOf(
    "full" to R.string.layout_for_full,
    "compact" to R.string.layout_for_compact,
    "calm" to R.string.layout_for_calm,
    "pull_requests" to R.string.layout_for_pull_requests,
)

@Composable
private fun LayoutMenu(layout: SessionLayout, actions: List<LayoutAction>, onAct: (LayoutAction) -> Unit) = Box {
    var isOpen by remember { mutableStateOf(false) }
    IconButton({ isOpen = true }) { Icon(painterResource(R.drawable.ic_more), stringResource(R.string.layout_more, layout.name)) }
    DropdownMenu(isOpen, { isOpen = false }) {
        for (action in actions) {
            DropdownMenuItem(
                { Text(stringResource(action.label)) },
                onClick = {
                    isOpen = false
                    onAct(action)
                },
            )
        }
    }
}
