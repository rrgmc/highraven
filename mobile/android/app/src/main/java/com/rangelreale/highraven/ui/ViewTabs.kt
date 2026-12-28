package com.rangelreale.highraven.ui

import androidx.activity.compose.BackHandler
import androidx.annotation.StringRes
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.PrimaryScrollableTabRow
import androidx.compose.material3.RadioButton
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.CustomAccessibilityAction
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.customActions
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.store.ViewList
import kotlinx.coroutines.launch
import kotlinx.serialization.json.JsonObject

/** What can be done with a view, by a long press on its tab, and by name for who cannot do that. */
private enum class ViewAction(@param:StringRes val label: Int) {
    Rename(R.string.view_rename),
    MoveLeft(R.string.view_move_left),
    MoveRight(R.string.view_move_right),
    Duplicate(R.string.view_duplicate),
    Delete(R.string.view_delete),
    ;

    fun isPossible(at: Int, count: Int) = when (this) {
        Rename, Duplicate -> true
        MoveLeft -> at > 0
        MoveRight -> at < count - 1
        Delete -> count > 1
    }
}

/** The views, a tab each. Only the one that shows is there; the others keep their place. */
@Composable
internal fun ViewsScreen(
    state: BoardState,
    views: Views,
    types: ViewTypes,
    search: SessionSearch,
    look: Look,
    onOpen: (Session) -> Unit,
    onViews: ((Views) -> Views) -> Unit,
    modifier: Modifier = Modifier,
    lastView: () -> String? = { null },
) {
    val tabs = views.views
    val ids = tabs.map { it.id }
    val latest by rememberUpdatedState(ids)
    val pager = rememberPagerState(ids.indexOf(look.view ?: lastView()).coerceAtLeast(0)) { latest.size }
    val scope = rememberCoroutineScope()
    LaunchedEffect(pager, ids) { snapshotFlow { pager.currentPage }.collect { look.view = ids.getOrNull(it) } }
    LaunchedEffect(look.nextView, ids) {
        val at = if (look.nextView == Look.FIRST) 0 else ids.indexOf(look.nextView)
        if (at >= 0) {
            pager.scrollToPage(at)
            look.view = ids[at]
            look.nextView = null
        }
    }

    // By ID, so that they stay with their view when the device is turned.
    var menuOf by rememberSaveable { mutableStateOf<String?>(null) }
    var renaming by rememberSaveable { mutableStateOf<String?>(null) }
    var deleting by rememberSaveable { mutableStateOf<String?>(null) }
    var isAdding by rememberSaveable { mutableStateOf(false) }
    var choosing by rememberSaveable { mutableStateOf<String?>(null) }

    fun act(view: View, action: ViewAction) = when (action) {
        ViewAction.Rename -> renaming = view.id
        ViewAction.MoveLeft -> onViews { it.moved(view.id, -1) }
        ViewAction.MoveRight -> onViews { it.moved(view.id, 1) }
        ViewAction.Duplicate -> {
            val id = ViewList.newId()
            onViews { it.duplicated(view.id, id) }
            look.nextView = id
        }
        ViewAction.Delete -> deleting = view.id
    }

    Column(modifier.fillMaxSize()) {
        val current = pager.currentPage.coerceIn(tabs.indices)
        PrimaryScrollableTabRow(current, edgePadding = 4.dp, minTabWidth = 48.dp) {
            tabs.forEachIndexed { at, view ->
                val others = ViewAction.entries.filter { it.isPossible(at, tabs.size) }.map { action ->
                    CustomAccessibilityAction(stringResource(action.label)) {
                        act(view, action)
                        true
                    }
                }
                val edit = types[view.type]?.let { type ->
                    CustomAccessibilityAction(stringResource(type.formTitle)) {
                        look.editing = view.id
                        true
                    }
                }
                val choose = types[view.type]?.menuChoice?.let { label ->
                    CustomAccessibilityAction(stringResource(label)) {
                        choosing = view.id
                        true
                    }
                }
                ViewTab(
                    nameOf(view, types),
                    isShown = at == current,
                    actions = others + listOfNotNull(choose, edit),
                    onMenu = { menuOf = view.id },
                    onShow = { scope.launch { pager.animateScrollToPage(at) } },
                )
            }
            AddTab { isAdding = true }
        }
        HorizontalPager(pager, Modifier.fillMaxSize(), key = { ids.getOrNull(it) ?: it }) { page ->
            val view = tabs.getOrNull(page) ?: return@HorizontalPager
            val type = types[view.type]
            // The pager would have it in the middle.
            Box(Modifier.fillMaxSize()) {
                if (type == null) {
                    Text(stringResource(R.string.view_unknown), Modifier.verticalScroll(rememberScrollState()).padding(16.dp))
                } else {
                    type.Content(
                        ShownView(
                            state,
                            view.settings,
                            search,
                            onOpen,
                            onChange = { how -> onViews { it.withSettings(view.id, how) } },
                            onEdit = { look.editing = view.id },
                        ),
                    )
                }
            }
        }
    }

    menuOf?.let { views[it] }?.let { view ->
        val choice = types[view.type]?.menuChoice?.let { label ->
            label to {
                menuOf = null
                choosing = view.id
            }
        }
        ViewMenu(nameOf(view, types), ids.indexOf(view.id), tabs.size, choice, onDismiss = { menuOf = null }) { action ->
            // One more step is often wanted, and the tab is seen to move.
            if (action != ViewAction.MoveLeft && action != ViewAction.MoveRight) menuOf = null
            act(view, action)
        }
    }
    choosing?.let { views[it] }?.let { view ->
        types[view.type]?.MenuChoice(view.settings, { how -> onViews { it.withSettings(view.id, how) } }) { choosing = null }
    }
    renaming?.let { views[it] }?.let { view ->
        NameDialog(R.string.view_rename_title, R.string.view_rename_yes, nameOf(view, types), onDismiss = { renaming = null }) { name ->
            renaming = null
            onViews { all -> all.changed(view.id) { it.copy(name = name) } }
        }
    }
    deleting?.let { views[it] }?.let { view ->
        AlertDialog(
            onDismissRequest = { deleting = null },
            confirmButton = {
                TextButton(
                    onClick = {
                        deleting = null
                        onViews { it.without(view.id) }
                    },
                ) { Text(stringResource(R.string.view_delete_yes)) }
            },
            dismissButton = { TextButton({ deleting = null }) { Text(stringResource(R.string.cancel)) } },
            title = { Text(stringResource(R.string.view_delete_title, nameOf(view, types))) },
            text = { Text(stringResource(R.string.view_delete_text)) },
        )
    }
    if (isAdding) {
        AddDialog(types, views, onDismiss = { isAdding = false }) { type, name ->
            isAdding = false
            val id = ViewList.newId()
            onViews { it.added(View(id, name, type.id, type.newSettings())) }
            // What it is to show is the next question.
            look.nextView = id
            look.editing = id
        }
    }
}

private fun Views.withSettings(id: String, how: (JsonObject) -> JsonObject) =
    changed(id) { it.copy(settings = how(it.settings)) }

/** One without a name, which only another version can have written, goes by its type. */
@Composable
private fun nameOf(view: View, types: ViewTypes): String =
    view.name.ifBlank { types[view.type]?.let { stringResource(it.label) } ?: view.type.ifBlank { stringResource(R.string.view_unnamed) } }

@Composable
private fun ViewTab(name: String, isShown: Boolean, actions: List<CustomAccessibilityAction>, onMenu: () -> Unit, onShow: () -> Unit) = Box(
    Modifier
        .combinedClickable(
            role = Role.Tab,
            onLongClickLabel = stringResource(R.string.view_more),
            onLongClick = onMenu,
            onClick = onShow,
        )
        .semantics {
            selected = isShown
            customActions = actions
        }
        .heightIn(min = 48.dp)
        .widthIn(max = 240.dp)
        .padding(horizontal = 16.dp, vertical = 12.dp),
    contentAlignment = Alignment.Center,
) {
    Text(
        name,
        color = if (isShown) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.titleSmall,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

@Composable
private fun AddTab(onAdd: () -> Unit) = Box(
    Modifier.clickable(role = Role.Button, onClick = onAdd).heightIn(min = 48.dp).widthIn(min = 48.dp),
    contentAlignment = Alignment.Center,
) {
    Icon(painterResource(R.drawable.ic_add), stringResource(R.string.view_add), tint = MaterialTheme.colorScheme.onSurfaceVariant)
}

/** At the bottom, so that the tabs are seen, and nothing moves while a tab does. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ViewMenu(name: String, at: Int, count: Int, choice: Pair<Int, () -> Unit>?, onDismiss: () -> Unit, onAct: (ViewAction) -> Unit) {
    ModalBottomSheet(onDismiss, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
        Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(bottom = 16.dp)) {
            Text(
                name,
                Modifier.padding(horizontal = 24.dp).semantics { heading() },
                style = MaterialTheme.typography.titleLarge,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            SmallText(
                stringResource(R.string.view_place, at + 1, count),
                Modifier.padding(start = 24.dp, end = 24.dp, bottom = 8.dp).semantics { liveRegion = LiveRegionMode.Polite },
            )
            if (choice != null) ViewMenuItem(choice.first, onClick = choice.second)
            for (action in ViewAction.entries) {
                val isPossible = action.isPossible(at, count)
                ViewMenuItem(action.label, isPossible, R.string.view_delete_last.takeIf { action == ViewAction.Delete && !isPossible }) { onAct(action) }
            }
        }
    }
}

@Composable
private fun ViewMenuItem(@StringRes label: Int, isPossible: Boolean = true, @StringRes why: Int? = null, onClick: () -> Unit) = Column(
    Modifier
        .fillMaxWidth()
        .clickable(isPossible, role = Role.Button, onClick = onClick)
        .heightIn(min = 52.dp)
        .padding(horizontal = 24.dp, vertical = 8.dp),
    verticalArrangement = Arrangement.Center,
) {
    val color = MaterialTheme.colorScheme.onSurface
    Text(
        stringResource(label),
        color = if (isPossible) color else color.copy(alpha = DISABLED),
        style = MaterialTheme.typography.bodyLarge,
    )
    if (why != null) SmallText(stringResource(why), maxLines = 3)
}

/** Asks for a name, which cannot be empty. */
@Composable
internal fun NameDialog(@StringRes title: Int, @StringRes yes: Int, start: String, onDismiss: () -> Unit, onDone: (String) -> Unit) {
    var name by rememberSaveable(stateSaver = TextFieldValue.Saver) { mutableStateOf(TextFieldValue(start, TextRange(start.length))) }
    val focus = remember { FocusRequester() }
    ViewDialog(title, yes, name.text, onDismiss, onDone) {
        NameField(name, { name = it }, Modifier.focusRequester(focus)) { onDone(name.text.trim()) }
    }
    LaunchedEffect(Unit) { focus.requestFocus() }
}

/** Its type first, once there is more than one, and its name, which is the type's until one writes another. */
@Composable
private fun AddDialog(types: ViewTypes, views: Views, onDismiss: () -> Unit, onDone: (ViewType, String) -> Unit) {
    var chosen by rememberSaveable { mutableStateOf(types.all.first().id) }
    val type = types[chosen] ?: types.all.first()
    var written by rememberSaveable(stateSaver = TextFieldValue.Saver) { mutableStateOf(TextFieldValue()) }
    var isWritten by rememberSaveable { mutableStateOf(false) }
    val name = if (isWritten) written else views.freeName(stringResource(type.label)).let { TextFieldValue(it, TextRange(it.length)) }
    ViewDialog(R.string.view_add, R.string.view_add_yes, name.text, onDismiss, { onDone(type, it) }) {
        if (types.all.size > 1) {
            Column(Modifier.selectableGroup()) {
                types.all.forEach { one ->
                    Row(
                        Modifier.fillMaxWidth().selectable(one == type, role = Role.RadioButton) { chosen = one.id }.padding(vertical = 8.dp),
                        Arrangement.spacedBy(12.dp),
                        Alignment.CenterVertically,
                    ) {
                        RadioButton(one == type, onClick = null)
                        Column {
                            Text(stringResource(one.label), style = MaterialTheme.typography.bodyLarge)
                            SmallText(stringResource(one.about), maxLines = 3)
                        }
                    }
                }
            }
        }
        NameField(
            name,
            {
                // Also told of when only the cursor moves.
                if (isWritten || it.text != name.text) {
                    written = it
                    isWritten = true
                }
            },
        ) { onDone(type, name.text.trim()) }
    }
}

@Composable
private fun NameField(name: TextFieldValue, onChange: (TextFieldValue) -> Unit, modifier: Modifier = Modifier, onDone: () -> Unit) =
    OutlinedTextField(
        name,
        onChange,
        modifier.fillMaxWidth(),
        label = { Text(stringResource(R.string.view_name)) },
        trailingIcon = {
            if (name.text.isNotEmpty()) {
                IconButton({ onChange(TextFieldValue()) }) { Icon(painterResource(R.drawable.ic_clear), stringResource(R.string.view_name_clear)) }
            }
        },
        singleLine = true,
        keyboardOptions = KeyboardOptions(KeyboardCapitalization.Sentences, imeAction = ImeAction.Done),
        keyboardActions = KeyboardActions { if (name.text.isNotBlank()) onDone() },
    )

@Composable
private fun ViewDialog(
    @StringRes title: Int,
    @StringRes yes: Int,
    name: String,
    onDismiss: () -> Unit,
    onDone: (String) -> Unit,
    content: @Composable () -> Unit,
) = AlertDialog(
    onDismissRequest = onDismiss,
    confirmButton = { TextButton({ onDone(name.trim()) }, enabled = name.isNotBlank()) { Text(stringResource(yes)) } },
    dismissButton = { TextButton(onDismiss) { Text(stringResource(R.string.cancel)) } },
    title = { Text(stringResource(title)) },
    text = { Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(12.dp)) { content() } },
)

/** The settings of one view, over the whole screen. */
@Composable
internal fun ViewFormPage(
    state: BoardState,
    view: View,
    type: ViewType,
    messages: SnackbarHostState,
    onViews: ((Views) -> Views) -> Unit,
    onBack: () -> Unit,
) {
    BackHandler(onBack = onBack)
    Page(stringResource(type.formTitle), onBack, messages, subject = view.name) { modifier ->
        Box(modifier) { type.Form(ShownForm(state, view.settings) { how -> onViews { it.withSettings(view.id, how) } }) }
    }
}
