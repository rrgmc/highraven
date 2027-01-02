package com.rangelreale.highraven.ui

import android.content.res.Resources
import androidx.annotation.DrawableRes
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.RadioButton
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.CustomAccessibilityAction
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.customActions
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.rangelreale.highraven.ChangeResult
import com.rangelreale.highraven.R
import com.rangelreale.highraven.SessionMarks
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.ChangeAnswer
import com.rangelreale.highraven.live.LookAnswer
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.CategorySource
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionCategory
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.canBeSetAside
import com.rangelreale.highraven.meaning.isSetAside
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch

/** What a viewer may change of a session, wherever one shows. */
internal class SessionMenu(
    val open: (Session) -> Unit,
    /** From the session's own page, where Hide would hide what one looks at. */
    val openOnPage: (Session) -> Unit,
    /** Null when nothing is on its way. */
    val underWay: (sessionId: String) -> SessionChange?,
    val change: (Session, SessionChange) -> Unit,
)

/** Null where sessions only show, as in previews. */
internal val LocalSessionMenu = compositionLocalOf<SessionMenu?> { null }

/** Gives [content] the menu, and shows it over it. The look of a pill has a page in its place. */
@Composable
internal fun WithSessionMenu(
    board: BoardState,
    marks: SessionMarks,
    /** The session whose details show, as the board seldom has an archived one. */
    details: Session? = null,
    /** Null where the looks of pills cannot be changed. */
    setLook: (suspend (Fingerprint, ChosenLook) -> LookAnswer)? = null,
    content: @Composable () -> Unit,
) {
    val state by marks.state.collectAsStateWithLifecycle()
    // Another session in the details closes the menu of the one before.
    var openFor by rememberSaveable(details?.id) { mutableStateOf<String?>(null) }
    var openAt by rememberSaveable(details?.id) { mutableStateOf(SheetPart.Menu) }
    var noteFor by rememberSaveable(details?.id) { mutableStateOf<String?>(null) }
    var renameFor by rememberSaveable(details?.id) { mutableStateOf<String?>(null) }
    var pill by rememberSaveable(details?.id) { mutableStateOf<PillOwner?>(null) }
    fun open(session: Session, part: SheetPart) {
        openAt = part
        openFor = session.id
    }
    val menu = SessionMenu(
        { open(it, SheetPart.Menu) },
        { open(it, SheetPart.PageMenu) },
        { state.of(board.collector?.fingerprint, it) },
        marks::change,
    )
    val behind = rememberSaveableStateHolder()
    val collector = board.collector
    pill?.let { owner ->
        if (setLook != null && collector != null) {
            PillPage(owner, board, { setLook(collector.fingerprint, it) }) { pill = null }
            return
        }
    }
    behind.SaveableStateProvider("content") {
        CompositionLocalProvider(
            LocalSessionMenu provides menu,
            LocalPillLooks provides board.data.looks,
            LocalAttention provides board.data.attention,
            content = content,
        )
    }

    fun find(id: String?) = id?.let { board.data.find(it) ?: details?.takeIf { one -> one.id == it } }
    val noted = find(noteFor)
    LaunchedEffect(noteFor, noted == null) { if (noted == null) noteFor = null }
    if (noted != null) NoteDialog(noted, board, menu) { noteFor = null }
    val renamed = find(renameFor)
    LaunchedEffect(renameFor, renamed == null) { if (renamed == null) renameFor = null }
    if (renamed != null) TitleDialog(renamed, board, menu) { renameFor = null }
    val session = find(openFor)
    // It can have been archived elsewhere meanwhile. The menu does not come back with it.
    LaunchedEffect(openFor, session == null) { if (session == null) openFor = null }
    if (session != null) {
        val onPill = { owner: PillOwner -> pill = owner }.takeIf { setLook != null }
        CompositionLocalProvider(LocalAttention provides board.data.attention) {
            SessionSheet(session, board, menu, openAt, onPill, { noteFor = session.id }, { renameFor = session.id }) { openFor = null }
        }
    }
}

/** Says how each change ended, on whatever screen one is by then. */
@Composable
internal fun ChangeMessages(board: BoardState, marks: SessionMarks, messages: SnackbarHostState) {
    val resources by rememberUpdatedState(LocalResources.current)
    val latest by rememberUpdatedState(board)
    LaunchedEffect(marks, messages) {
        // A newer one takes the place of the one that shows, and waits for a message of something else.
        marks.state.map { it.result }.distinctUntilChanged().collectLatest { result ->
            if (result == null) return@collectLatest
            val canUndo = result.undo != null && latest.collector?.fingerprint == result.asked.collector
            val answer = messages.showSnackbar(
                changeText(resources, result, latest.data.categories, latest.data.attention),
                if (canUndo) resources.getString(R.string.undo) else null,
                duration = SnackbarDuration.Long,
            )
            if (answer == SnackbarResult.ActionPerformed) marks.undo(result) else marks.said(result)
        }
    }
}

internal fun changeText(
    resources: Resources,
    result: ChangeResult,
    categories: Categories,
    attention: AttentionChoices = AttentionChoices(),
): String {
    val asked = result.asked
    val title = shortened(asked.title).ifEmpty { resources.getString(R.string.no_title) }
    return when (result.answer) {
        ChangeAnswer.NoAnswer -> resources.getString(R.string.change_no_answer, asked.collectorName)
        ChangeAnswer.Outdated -> resources.getString(R.string.change_outdated, title)
        ChangeAnswer.Refused -> resources.getString(R.string.change_refused, asked.collectorName)
        ChangeAnswer.Unknown -> resources.getString(
            if (asked.change is SessionChange.SetCategory) R.string.change_unknown_category else R.string.change_unknown,
            asked.collectorName,
        )
        ChangeAnswer.Done -> when (val change = asked.change) {
            is SessionChange.Archive -> resources.getString(if (change.isArchived) R.string.archived_done else R.string.unarchived_done, title)
            is SessionChange.SetCategory -> when (val id = change.category) {
                null -> resources.getString(R.string.category_default_done, title)
                0L -> resources.getString(R.string.category_none_done, title)
                else -> resources.getString(R.string.category_done, categories.nameOf(id), title)
            }
            is SessionChange.SetTitle -> resources.getString(if (change.title != null) R.string.renamed_done else R.string.title_restored_done, title)
            is SessionChange.SetAside -> resources.getString(if (change.wait != null) R.string.aside_done else R.string.taken_back_done, title)
            is SessionChange.SetLevel -> when (change.note) {
                null -> resources.getString(R.string.level_done, Texts.level(attention, change.level.id), title)
                "" -> resources.getString(R.string.note_removed_done, title)
                else -> resources.getString(R.string.note_done, title)
            }
            is SessionChange.SetSwitch ->
                resources.getString(if (change.isOn) R.string.switch_on_done else R.string.switch_off_done, Texts.switchName(attention, change.choice.id), title)
        }
    }
}

/** Enough to know which one it is, as a message has to leave room for its button. */
private fun shortened(title: String): String {
    if (title.codePointCount(0, title.length) <= LONGEST_TITLE) return title
    return title.substring(0, title.offsetByCodePoints(0, LONGEST_TITLE)).trimEnd() + "…"
}

private const val LONGEST_TITLE = 60

private fun Categories.nameOf(id: Long) = if (id == 0L) Texts.UNCATEGORIZED else categories.find { it.id == id }?.name.orEmpty()

/** What a tap and a long press on a session do. */
internal class SessionClicks(
    val open: () -> Unit,
    val openLabel: String,
    val menu: (() -> Unit)?,
    val menuLabel: String,
)

/** The menu of the long press is an action for TalkBack too. */
internal fun Modifier.clicks(on: SessionClicks): Modifier {
    if (on.menu == null) return clickable(onClickLabel = on.openLabel, onClick = on.open)
    val action = CustomAccessibilityAction(on.menuLabel) {
        on.menu()
        true
    }
    return semantics { customActions = listOf(action) }
        .combinedClickable(onClickLabel = on.openLabel, onLongClickLabel = on.menuLabel, onLongClick = on.menu, onClick = on.open)
}

@Composable
internal fun sessionClicks(session: Session, onOpen: () -> Unit): SessionClicks {
    val menu = LocalSessionMenu.current
    return SessionClicks(
        onOpen,
        stringResource(R.string.open_details),
        menu?.let { { it.open(session) } },
        stringResource(if (session.isArchived) R.string.session_menu_archived else R.string.session_menu),
    )
}

/** Shows only while a change is on its way: until then the session is as it was. */
@Composable
internal fun ChangeUnderWay(session: Session) {
    val change = LocalSessionMenu.current?.underWay(session.id) ?: return
    Row(
        Modifier.semantics(mergeDescendants = true) { liveRegion = LiveRegionMode.Polite },
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        CircularProgressIndicator(Modifier.size(14.dp), strokeWidth = 2.dp)
        SmallText(stringResource(underWayText(change)))
    }
}

private fun underWayText(change: SessionChange) = when (change) {
    is SessionChange.Archive -> if (change.isArchived) R.string.archiving else R.string.unarchiving
    is SessionChange.SetCategory -> R.string.setting_category
    is SessionChange.SetTitle -> if (change.title != null) R.string.renaming else R.string.restoring_title
    is SessionChange.SetAside -> if (change.wait != null) R.string.setting_aside else R.string.taking_back
    is SessionChange.SetLevel -> if (change.note == null) R.string.setting_level else R.string.setting_note
    is SessionChange.SetSwitch -> if (change.isOn) R.string.setting_switch else R.string.clearing_switch
}

/** Why nothing can be changed of the session now. Null when it can. */
@Composable
internal fun whyNoChange(session: Session, board: BoardState, menu: SessionMenu): String? {
    val underWay = menu.underWay(session.id)
    return when {
        !board.isLive -> stringResource(R.string.change_not_connected, board.collector?.name.orEmpty())
        underWay != null -> stringResource(underWayText(underWay))
        else -> null
    }
}

/** In the bar of the details. */
@Composable
internal fun SessionMenuButton(session: Session) {
    val menu = LocalSessionMenu.current ?: return
    IconButton({ menu.openOnPage(session) }) {
        Icon(painterResource(R.drawable.ic_more), stringResource(if (session.isArchived) R.string.session_menu_archived else R.string.session_menu_page))
    }
}

/** Under the bar of the details of an archived session. */
@Composable
internal fun ArchivedNote(session: Session, isLive: Boolean) {
    if (!session.isArchived) return
    val menu = LocalSessionMenu.current
    Surface(Modifier.fillMaxWidth(), color = MaterialTheme.colorScheme.secondaryContainer) {
        Row(
            Modifier.heightIn(min = 48.dp).padding(start = 16.dp, end = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                stringResource(R.string.session_archived),
                Modifier.weight(1f).padding(vertical = 8.dp).semantics { liveRegion = LiveRegionMode.Polite },
                style = MaterialTheme.typography.bodyMedium,
            )
            if (menu != null) {
                TextButton(
                    { menu.change(session, SessionChange.Archive(false)) },
                    enabled = isLive && menu.underWay(session.id) == null,
                ) { Text(stringResource(R.string.unarchive)) }
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun SessionSheet(
    session: Session,
    board: BoardState,
    menu: SessionMenu,
    openAt: SheetPart,
    onPill: ((PillOwner) -> Unit)?,
    onNote: () -> Unit,
    onRename: () -> Unit,
    onClosed: () -> Unit,
) {
    val sheet = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    val scope = rememberCoroutineScope()
    var part by rememberSaveable(session.id) { mutableStateOf(openAt) }
    val pills = if (onPill == null) emptyList() else pillsOf(session)
    val why = whyNoChange(session, board, menu)
    val isEnabled = why == null

    fun leave(then: () -> Unit = {}) {
        scope.launch { sheet.hide() }.invokeOnCompletion {
            onClosed()
            then()
        }
    }
    fun change(change: SessionChange) {
        menu.change(session, change)
        leave()
    }
    ModalBottomSheet(onDismissRequest = onClosed, sheetState = sheet) {
        // It scrolls for a large text size, a low window or many categories.
        Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(bottom = 16.dp)) {
            Text(
                when (part) {
                    SheetPart.Menu, SheetPart.PageMenu -> titleOf(session)
                    SheetPart.Attention -> stringResource(R.string.attention_title)
                    SheetPart.Categories -> stringResource(R.string.category_title)
                    SheetPart.Pills -> stringResource(R.string.pill_which)
                },
                Modifier.padding(horizontal = 24.dp).semantics { heading() },
                style = MaterialTheme.typography.titleLarge,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis,
            )
            if (why != null) {
                Text(
                    why,
                    Modifier.padding(horizontal = 24.dp, vertical = 8.dp).semantics { liveRegion = LiveRegionMode.Polite },
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
            when (part) {
                SheetPart.Attention -> AttentionPart(session, isEnabled, onSame = { leave() }, onNote = { leave(onNote) }, onChange = ::change)
                SheetPart.Categories -> CategoryChoices(session, board, isEnabled) { chosen ->
                    if (chosen == session.category.chosen) leave() else change(chosen)
                }
                SheetPart.Pills -> pills.forEach { owner ->
                    MenuItem(owner.field.titled(owner.name), owner.name.takeIf { owner.field == Field.Project && owner.field.nameOf(it) != it }, board.isLive) { leave { onPill?.invoke(owner) } }
                }
                SheetPart.Menu, SheetPart.PageMenu -> {
                    if (session.isSetAside) {
                        MenuItem(stringResource(R.string.take_back), stringResource(R.string.take_back_text), isEnabled, R.drawable.ic_resume) {
                            change(SessionChange.SetAside(null))
                        }
                    } else if (session.canBeSetAside) {
                        MenuItem(stringResource(R.string.set_aside), stringResource(R.string.set_aside_text), isEnabled, R.drawable.ic_pause) {
                            change(SessionChange.SetAside(session.wait))
                        }
                    }
                    val choices = board.data.attention
                    if (choices.levels.isNotEmpty()) {
                        val now = momentOf(board)
                        val level = session.attention?.let { Texts.attention(choices, it, now) } ?: Texts.level(choices, "")
                        MenuItem(stringResource(R.string.attention_choose), level, isEnabled, R.drawable.ic_bell, leadsOn = true) { part = SheetPart.Attention }
                    }
                    SwitchItems(session, isEnabled, ::change)
                    if (session.isArchived || part == SheetPart.Menu) {
                        MenuItem(
                            stringResource(if (session.isArchived) R.string.unarchive else R.string.archive),
                            if (session.isArchived) null else stringResource(R.string.archive_text),
                            isEnabled,
                            if (session.isArchived) R.drawable.ic_show else R.drawable.ic_hide,
                        ) { change(SessionChange.Archive(!session.isArchived)) }
                    }
                    if (board.data.canRename) TitleItems(session, isEnabled, onRename = { leave(onRename) }, ::change)
                    MenuItem(stringResource(R.string.category_choose), categoryText(session), isEnabled, R.drawable.ic_category, leadsOn = true) { part = SheetPart.Categories }
                    if (pills.isNotEmpty()) {
                        MenuItem(stringResource(R.string.pill_choose), stringResource(R.string.pill_choose_text), board.isLive, R.drawable.ic_pill, leadsOn = true) { part = SheetPart.Pills }
                    }
                }
            }
        }
    }
}

private enum class SheetPart { Menu, PageMenu, Attention, Categories, Pills }

/** Those whose looks can be changed here. */
private fun pillsOf(session: Session): List<PillOwner> = listOf(
    PillOwner(Field.Project, session.project),
    PillOwner(Field.Account, session.account),
    PillOwner(Field.Agent, session.agent),
    PillOwner(Field.Machine, session.machine),
).filter { it.name.isNotEmpty() }

/** One that [leadsOn] to more choices has an arrow at its end, so that it does not look like a heading. */
@Composable
internal fun MenuItem(
    text: String,
    more: String?,
    isEnabled: Boolean,
    @DrawableRes icon: Int? = null,
    leadsOn: Boolean = false,
    onClick: () -> Unit,
) = Row(
    Modifier
        .fillMaxWidth()
        .clickable(isEnabled, role = Role.Button, onClick = onClick)
        .alpha(if (isEnabled) 1f else DISABLED)
        .heightIn(min = 56.dp)
        .padding(horizontal = 24.dp, vertical = 8.dp),
    horizontalArrangement = Arrangement.spacedBy(16.dp),
    verticalAlignment = Alignment.CenterVertically,
) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    if (icon != null) Icon(painterResource(icon), null, Modifier.size(24.dp), quiet)
    Column(Modifier.weight(1f)) {
        Text(text, style = MaterialTheme.typography.bodyLarge)
        if (more != null) SmallText(more, maxLines = Int.MAX_VALUE)
    }
    if (leadsOn) Icon(painterResource(R.drawable.ic_folded), null, Modifier.size(24.dp), quiet)
}

/** Material's own for what cannot be used now. */
internal const val DISABLED = 0.38f

/** The change that would make it what it is. */
private val SessionCategory.chosen: SessionChange.SetCategory
    get() = SessionChange.SetCategory(id.takeIf { source == CategorySource.Manual })

/** As on the desktop: what was put there by hand is chosen, else the project's default. */
@Composable
private fun CategoryChoices(session: Session, board: BoardState, isEnabled: Boolean, onChoose: (SessionChange.SetCategory) -> Unit) {
    val categories = board.data.categories
    val chosen = session.category.chosen.category
    Text(
        stringResource(R.string.category_scope),
        Modifier.padding(horizontal = 24.dp, vertical = 8.dp),
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.bodyMedium,
    )
    Column(Modifier.selectableGroup()) {
        @Composable
        fun choice(category: Long?, text: String, more: String? = null, color: String = "") =
            Choice(text, more, chosen == category, isEnabled, { colorFrom(color)?.let { Dot(it) } }) { onChoose(SessionChange.SetCategory(category)) }

        for (category in categories.categories) choice(category.id, category.name, color = category.color)
        choice(0, Texts.UNCATEGORIZED)
        HorizontalDivider(Modifier.padding(horizontal = 24.dp, vertical = 4.dp), color = MaterialTheme.colorScheme.outlineVariant)
        val default = categories.nameOf(categories.projects[session.project] ?: 0)
        val project = session.project
        choice(
            null,
            stringResource(R.string.category_default),
            if (project.isEmpty()) default else stringResource(R.string.category_default_is, Texts.project(project), default),
        )
    }
}

/** One of several, with its [mark] before its words. */
@Composable
internal fun Choice(
    text: String,
    more: String?,
    isChosen: Boolean,
    isEnabled: Boolean,
    mark: @Composable () -> Unit = {},
    onChoose: () -> Unit,
) = Row(
    Modifier
        .fillMaxWidth()
        .selectable(isChosen, isEnabled, Role.RadioButton, onClick = onChoose)
        .alpha(if (isEnabled) 1f else DISABLED)
        .heightIn(min = 56.dp)
        .padding(horizontal = 24.dp, vertical = 4.dp),
    horizontalArrangement = Arrangement.spacedBy(12.dp),
    verticalAlignment = Alignment.CenterVertically,
) {
    RadioButton(isChosen, onClick = null)
    mark()
    Column(Modifier.weight(1f)) {
        Text(text, style = MaterialTheme.typography.bodyLarge)
        if (more != null) SmallText(more, maxLines = Int.MAX_VALUE)
    }
}
